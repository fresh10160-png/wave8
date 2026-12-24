/* SPDX-License-Identifier: MPL-2.0 */
/* SCAN-8's screen and panel. Part of the unity build after the platform (gfx.c, announce.c are in scope); the sound is
 * dsp/engine.c, the clock and sequencer dsp/seq.c. */
#include "fastmath.h"
#include "dsp/engine.h"
#include "dsp/seq.h"
#include "dsp/tables.h"
#include "programs.h"

#define NBANK 40u                        /* sounds to a store object (its payload: 3,584 bytes at most) */
#define NUSER (2u * NBANK)
#define NPROG (NFACTORY + NUSER)

/* ------------------------------------------------------------- the data --- */
#define SET_MAGIC 0x33533857u            /* "W8S3" */
#define SET_MAGIC2 0x32533857u           /* before 1.2: the same, but 9 ms ticks were the default */
typedef struct {
    uint32_t magic;
    uint8_t prog, pattern;
    int8_t octave, tune;                 /* tune: cents */
    uint8_t spk_auto, usb_full, clock_auto, channel;   /* the speaker off while USB records; .. */
    int8_t curve;
    uint8_t steps, tol, basis;           /* the hardware: software ticks 0..2, how unlike the voice cards are, stereo base */
} settings_t;
static settings_t set;

#define USER_MAGIC 0x32553857u
static struct { uint32_t magic; program_t p[NBANK]; } user[2];    /* a name of 0: an empty slot */
_Static_assert(sizeof user[0] <= 3584u, "a bank of sounds fits its store object");
static program_t *user_at(uint32_t i) { return &user[i / NBANK].p[i % NBANK]; }
#define PAT_MAGIC 0x32503857u
static struct { uint32_t magic; pattern_t p[NPAT / 2u]; } patio;  /* a store object's worth of patterns, on its way */

static char prog_name[16];
static uint8_t dirty_prog, dirty_pat, dirty_set;

/* ----------------------------------------------------------------- text --- */
static void str_cat(char *d, const char *s) { while (*d) d++; while ((*d++ = *s++)) {} }
static void str_num(char *d, int32_t v)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    while (*d)
        d++;
    if (v < 0)
        *d++ = '-';
    do
        t[n++] = (char)('0' + u % 10u);
    while (u /= 10u);
    while (n)
        *d++ = t[--n];
    *d = 0;
}
static void str_num2(char *d, uint32_t v) { if (v < 10u) str_cat(d, "0"); str_num(d, (int32_t)v); }
static void str_dec(char *d, int32_t tenths)     /* 12.3 */
{
    str_num(d, tenths / 10);
    str_cat(d, ".");
    str_num(d, tenths % 10);
}
static void note_text(char *d, int32_t n)
{
    static const char *const N[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    d[0] = 0;
    str_cat(d, N[n % 12]);
    str_num(d, n / 12 - 1);
}

typedef struct { const char *name; int8_t lo, hi, def, step; uint8_t fmt; } pinfo_t;
#define X(id, name, lo, hi, def, step, fmt) {name, lo, hi, def, step, fmt},
static const pinfo_t PI[NPARAM] = {PARAM_LIST(X)};
#undef X
static const char *const DIV_NAME[8] = {"1/32", "1/16", "1/8T", "1/16.", "1/8", "1/8.", "1/4", "1/4."};

static void time_text(char *d, float s)
{
    int32_t ms = (int32_t)(s * 1000.0f + 0.5f);
    if (ms < 1000) {
        str_num(d, ms);
        str_cat(d, "ms");
    } else {
        str_dec(d, ms / 100);
        str_cat(d, "s");
    }
}

static void hz_text(char *d, float hz)
{
    int32_t h = (int32_t)(hz + 0.5f);
    if (hz < 25.0f) str_dec(d, (int32_t)(hz * 10.0f + 0.5f)); else if (h < 1000) str_num(d, h); else str_dec(d, h / 100);
    str_cat(d, h < 1000 ? "Hz" : "kHz");
}

/* the knobs read as the original's display did: plain numbers */
static void value_text(uint32_t id, int32_t v, char *d)
{
    static const char *const SHAPE[] = {"TRI", "FALL", "RISE", "SQUARE"}, *const ARP[] = {"OFF", "UP", "DOWN", "UP DN", "PLAYED"};
    static const char *const STD[] = {"TRI", "PULSE", "SQUARE", "SAW"};
    d[0] = 0;
    switch (PI[id].fmt) {
    case F_SLOT: if (v >= 60) str_cat(d, STD[v - 60]); else str_num(d, v); break;
    case F_SEMI: if (v > 0) str_cat(d, "+"); str_num(d, v); break;
    case F_SCAN: str_cat(d, v ? "SMOOTH" : "STEP"); break;
    case F_SHAPE: str_cat(d, SHAPE[v & 3]); break;
    case F_DIV: str_cat(d, DIV_NAME[v & 7]); break;
    case F_ARP: str_cat(d, ARP[v % 5]); break;
    case F_PCT: str_num(d, (v * 100 + 31) / 63); break;
    case F_GATE: str_num(d, (v * 100 + 63) / 127); break;
    case F_GLIDE: if (!v) str_cat(d, "OFF"); else str_num(d, v); break;
    default: str_num(d, v); break;
    }
}

/* and what a number means, in words */
static const char *help(uint32_t id, int32_t v)
{
    static const char *const SW[] = {"SUB MOVES WITH THE OSC", "SUB STAYS AT WAVES SUB", "ENV 3 MOVES THE SUB", "SUB OFF"};
    static const char *const KEYB[] = {"8 NOTES, 1 VOICE EACH", "4 NOTES, 2 VOICES EACH", "2 NOTES, 4 VOICES EACH", "1 NOTE, ALL 8 VOICES"};
    static const char *const KW[] = {"KEYS LEAVE THE WAVE", "KEYS MOVE THE WAVE", "KEYS MOVE THE WAVE", "KEYS MOVE THE WAVE", "TABLE SPREAD OVER KEYS", "KEYS MOVE IT MORE", "KEYS MOVE IT MORE", "TWO WAVES A KEY"};
    static const char *const KF[] = {"KEYS LEAVE THE FILTER", "KEYS OPEN THE FILTER", "KEYS OPEN THE FILTER", "FILTER FOLLOWS 1:1", "MORE THAN 1:1", "MORE THAN 1:1", "MORE THAN 1:1", "FILTER FOLLOWS 1:2"};
    static const char *const KL[] = {"LOUD AT THE TOP", "LOUDER GOING UP", "LOUDER GOING UP", "LOUDER GOING UP", "KEYS EQUALLY LOUD", "LOUDER GOING DOWN", "LOUDER GOING DOWN", "LOUD AT THE BOTTOM"};
    static const char *const BD[] = {"BENDER OFF", "BENDS PITCH", "BENDS FILTER", "BENDS WAVES", "BENDS SUB PITCH", "BENDS PITCH + FILTER", "BENDS PITCH + WAVES", "BENDS FILTER + WAVES"};
    static const char *const BI[] = {"A TONE", "A MAJOR THIRD", "A FIFTH", "AN OCTAVE"};
    static const char *const DT[] = {"SUB IN UNISON", "SUB BEATS SLOWLY", "SUB BEATS", "SUB BEATS FASTER", "SUB BEATS MOST", "SUB A FIFTH UP", "SUB AN OCTAVE UP", "SUB TWO OCTAVES UP"};
    switch (id) {
    case P_TABLE: return TABLE_NAME[v];
    case P_UPPER: return v == 2 ? "STOPS AT THE TABLE'S END" : v ? "UPPER WAVES" : "PAST 63: UPPER WAVES";
    case P_SUBMODE: return SW[v & 3];
    case P_KEYB: return KEYB[v & 3];
    case P_KEYWAVE: return KW[v & 7];
    case P_KEYCUT: return KF[v & 7];
    case P_KEYLOUD: return KL[v & 7];
    case P_BENDTO: return BD[v & 7];
    case P_BENDINT: return BI[v & 3];
    case P_DETU: return DT[v & 7];
    case P_MODWAVE: return v ? "LFO MOVES THE WAVE" : "LFO TO WAVES: OFF";
    case P_MODCUT: return v ? "LFO MOVES THE FILTER" : "LFO TO FILTER: OFF";
    case P_MODLOUD: return v ? "LFO MOVES THE LOUDNESS" : "LFO TO LOUDNESS: OFF";
    case P_MODOSC: return v ? "LFO MOVES OSC PITCH" : "LFO TO OSC PITCH: OFF";
    case P_MODSUB: return v ? "LFO MOVES SUB PITCH" : "LFO TO SUB PITCH: OFF";
    case P_E3OSC: return v ? "ENV 3 MOVES OSC PITCH" : "ENV 3 TO OSC PITCH: OFF";
    case P_E3SUB: return v ? "ENV 3 MOVES SUB PITCH" : "ENV 3 TO SUB PITCH: OFF";
    case P_TOUCHW: return v ? "PRESSING MOVES THE WAVE" : "TOUCH TO WAVES: OFF";
    case P_TOUCHF: return v ? "PRESSING OPENS FILTER" : "TOUCH TO FILTER: OFF";
    case P_TOUCHL: return v ? "PRESSING MAKES IT LOUD" : "TOUCH TO LOUDNESS: OFF";
    case P_TOUCHM: return v ? "PRESSING BRINGS THE LFO" : "TOUCH TO LFO: OFF";
    case P_VELCUT: return v ? "VELOCITY OPENS FILTER" : "VELOCITY TO FILTER: OFF";
    case P_VELAMP: return v ? "VELOCITY MAKES IT LOUD" : "VELOCITY TO LOUDN: OFF";
    case P_SCAN: return v ? "BETWEEN WAVES (NOT 1982)" : "ONE WAVE AT A TIME";
    case P_GLIDE: return "GLIDE (NOT 1982)";
    case P_VDETUNE: return "VOICES APART (NOT 1982)";
    default: return id >= P_SEMI1 && id <= P_SEMI8 ? "SEMITONES FOR THIS VOICE" : "";
    }
}

/* ---------------------------------------------------------------- pages --- */
enum { S_HOME, S_EDIT, S_ENV, S_LFO, S_FX, S_VOICE, S_ARP, S_SEQ, S_GLO, NSECT };
enum { V_WAVES, V_FILTER, V_ENV1, V_ENV2, V_ENV3, V_LFO, V_SEQ, V_TEXT, V_CODES };
#define NONE 255u
#define X_TEMPO 200u                     /* knobs that are not a program's parameters */
#define X_SPK 201u
#define X_USB 202u
#define X_CLOCK 203u
#define X_CHAN 204u
#define X_TUNE 205u
#define X_CURVE 206u
#define X_SLEN 207u
#define X_SWING 208u
#define X_PATTERN 209u
#define X_NOTE 210u
#define X_GATE 211u
#define X_SWAVE 212u
#define X_SCUT 213u
#define X_STEPS 214u
#define X_TOL 215u
#define X_BASIS 216u
typedef struct { uint8_t sect, view; const char *title; uint8_t k[4]; } page_t;
static const page_t PAGE[] = {
    {S_HOME, V_WAVES, "PLAY", {P_WAVE, P_E1WAVE, P_CUT, P_RES}},
    {S_HOME, V_FILTER, "FILTER", {P_CUT, P_RES, P_E1CUT, P_KEYCUT}},
    {S_EDIT, V_WAVES, "WAVES", {P_WAVE, P_SUBWAVE, P_E1WAVE, P_E2LOUD}},
    {S_EDIT, V_CODES, "DIGITAL", {P_TABLE, P_UPPER, P_SUBMODE, P_DETU}},
    {S_EDIT, V_CODES, "KEYS TO", {P_KEYWAVE, P_KEYCUT, P_KEYLOUD, NONE}},
    {S_EDIT, V_CODES, "BENDER", {P_BENDTO, P_BENDINT, NONE, NONE}},
    {S_ENV, V_ENV1, "ENV 1  FILTER + WAVES", {P_A1, P_D1, P_S1, P_R1}},
    {S_ENV, V_ENV2, "ENV 2  LOUDNESS", {P_A2, P_D2, P_S2, P_R2}},
    {S_ENV, V_ENV3, "ENV 3", {P_A3, P_D3, P_E3AMT, NONE}},
    {S_ENV, V_CODES, "ENV 3 TO", {P_E3OSC, P_E3SUB, P_SUBMODE, NONE}},
    {S_LFO, V_LFO, "LFO", {P_LDELAY, P_LSHAPE, P_LRATE, P_MOD}},
    {S_LFO, V_CODES, "LFO TO", {P_MODWAVE, P_MODCUT, P_MODLOUD, NONE}},
    {S_LFO, V_CODES, "LFO TO PITCH", {P_MODOSC, P_MODSUB, NONE, NONE}},
    {S_FX, V_WAVES, "EFFECTS (NOT 1982)", {P_CHORUS, P_DMIX, P_RMIX, NONE}},
    {S_FX, V_WAVES, "DELAY", {P_DMIX, P_DTIME, P_DFB, NONE}},
    {S_FX, V_WAVES, "SPACE", {P_RMIX, P_RSIZE, P_RDARK, NONE}},
    {S_VOICE, V_CODES, "KEYBOARD", {P_KEYB, P_DETU, P_VELAMP, P_VELCUT}},
    {S_VOICE, V_CODES, "TOUCH", {P_TOUCHW, P_TOUCHF, P_TOUCHL, P_TOUCHM}},
    {S_VOICE, V_CODES, "HOLD SEL: ALL EIGHT", {P_SEMI1, P_SEMI2, P_SEMI3, P_SEMI4}},
    {S_VOICE, V_CODES, "HOLD SEL: ALL EIGHT", {P_SEMI5, P_SEMI6, P_SEMI7, P_SEMI8}},
    {S_VOICE, V_CODES, "EXTRAS", {P_SCAN, P_GLIDE, P_VDETUNE, NONE}},
    {S_ARP, V_WAVES, "ARPEGGIO", {P_ARPMODE, P_ARPDIV, P_ARPOCT, P_ARPGATE}},
    {S_ARP, V_WAVES, "ARPEGGIO", {P_ARPLATCH, X_TEMPO, NONE, NONE}},
    {S_SEQ, V_SEQ, "SEQUENCER", {X_TEMPO, X_SLEN, X_SWING, X_PATTERN}},
    {S_GLO, V_TEXT, "SOUND OUT", {X_SPK, X_USB, X_CLOCK, X_CHAN}},
    {S_GLO, V_TEXT, "HARDWARE", {X_STEPS, X_TOL, X_BASIS, NONE}},
    {S_GLO, V_TEXT, "TUNING", {X_TUNE, X_CURVE, NONE, NONE}},
};
#define NPAGE (sizeof PAGE / sizeof PAGE[0])
static const uint8_t SECT_BTN[NSECT] = {B_HOME, B_EDIT, B_ENV, B_LFO, B_FX, B_SEL, B_ARP, B_SEQ, B_GLO};

static struct {
    uint8_t page, bar;                   /* the page shown; the sequencer's bar 0..3 */
    uint32_t keys, btn;                  /* held at the last input */
    uint8_t sent[NKEYS], prs[NKEYS];     /* the note each held key started, so its end finds it */
    char msg[2][24];
    uint32_t msg_until;
    uint8_t redraw;                      /* bit 0 header, 1 view, 2 knobs */
    uint8_t rec, rec_step;               /* recording; the step a stopped recording is at */
    uint8_t chord[4], nchord, chord_vel, last[4], nlast, last_vel;   /* being entered; the last one played */
    uint8_t was_bar;
    int8_t was_oct;                      /* before the last OCT press */
    uint8_t save;                        /* the save page: 1 choosing a slot */
    uint8_t slot, cursor;
    char name[16];
    uint32_t steps_used;                 /* SEQ: step keys that did something else than toggle */
    uint32_t clear_until;
    int8_t live_step[NKEYS];
    float live_pos[NKEYS];
    uint32_t knob_at[2];                 /* recording: when the wave and the cutoff were last turned */
} ui;

static const page_t *page(void) { return &PAGE[ui.page]; }
static void touch_ui(uint32_t bits) { ui.redraw |= (uint8_t)bits; }

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++) ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++) ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1400u;
    touch_ui(1);
    if (ann_on()) {
        t[0] = 0;
        str_cat(t, ui.msg[0]);
        str_cat(t, " ");
        str_cat(t, ui.msg[1]);
        ann_say(t, 0, ANN_NOW);
    }
}

/* ------------------------------------------------------------- programs --- */
static const program_t *prog_at(uint32_t i) { return i < NFACTORY ? &FACTORY[i] : user_at(i - NFACTORY); }
static void prog_tag(uint32_t i, char *d)
{
    d[0] = 0;
    str_cat(d, i < NFACTORY ? "F" : "U");
    str_num2(d, (i < NFACTORY ? i : i - NFACTORY) + 1u);
}
static void prog_load(uint32_t i)
{
    const program_t *p;
    uint32_t k, f;
    if (i >= NPROG)
        i = 0;
    p = prog_at(i);
    if (!p->name[0])
        p = &FACTORY[NFACTORY - 1u];     /* an empty slot: a plain sound to start from */
    f = plat_lock();
    for (k = 0; k < NPARAM; k++)
        eng_p[k] = (int8_t)clamp(p->p[k], PI[k].lo, PI[k].hi);
    plat_unlock(f);
    for (k = 0; k < 15u; k++)
        prog_name[k] = prog_at(i)->name[0] ? p->name[k] : "EMPTY"[k < 5u ? k : 5u];
    prog_name[15] = 0;
    set.prog = (uint8_t)i;
    dirty_prog = 0;
    touch_ui(7);
}

static void pat_load(void)
{
    uint32_t h, i;
    for (h = 0; h < 2u; h++) {
        int n = plat_store_load(h ? OBJ_PAT_B : OBJ_PAT_A, &patio, sizeof patio);
        for (i = 0; i < NPAT / 2u; i++) {
            pattern_t *p = &pat[h * (NPAT / 2u) + i];
            if (n == (int)sizeof patio && patio.magic == PAT_MAGIC && patio.p[i].len >= 1u && patio.p[i].len <= NSTEP && patio.p[i].bpm >= 40u && patio.p[i].bpm <= 240u && patio.p[i].swing <= 12u)
                *p = patio.p[i];
            else {
                seq_clear(p);
                p->bpm = 112;
            }
        }
    }
}

static int pat_save(void)
{
    uint32_t h, i;
    int bad = 0;
    for (h = 0; h < 2u; h++) {
        patio.magic = PAT_MAGIC;
        for (i = 0; i < NPAT / 2u; i++)
            patio.p[i] = pat[h * (NPAT / 2u) + i];
        bad |= plat_store_save(h ? OBJ_PAT_B : OBJ_PAT_A, &patio, sizeof patio) != 0;
    }
    return bad ? -1 : 0;
}

static void settings_apply(void)
{
    plat_usb_audio_full(set.usb_full);
    seq_config(set.clock_auto, set.channel);
    eng_tune((float)set.tune);
    eng_hardware(set.steps, set.tol, set.basis);
    touch_curve(set.curve);
    pat_now = set.pattern;
}

static void settings_load(void)
{
    int n = plat_store_load(OBJ_SETTINGS, &set, sizeof set);
    if (n == (int)sizeof set && set.magic == SET_MAGIC2) {
        set.magic = SET_MAGIC;
        if (set.steps == 1u)
            set.steps = 2;
    }
    if (n != (int)sizeof set || set.magic != SET_MAGIC || set.prog >= NPROG || set.pattern >= NPAT || set.octave < -3 || set.octave > 3 || set.channel > 16u || set.steps > 2u || set.tol > 63u || set.basis > 63u) {
        settings_t d = {.magic = SET_MAGIC, .spk_auto = 1, .usb_full = 1, .clock_auto = 1, .steps = 2, .tol = 32, .basis = 40};
        set = d;
    }
    {
        uint32_t b, i;
        for (b = 0; b < 2u; b++)
            if (plat_store_load(b ? OBJ_USER2 : OBJ_USER, &user[b], sizeof user[b]) != (int)sizeof user[b] || user[b].magic != USER_MAGIC) {
                user[b].magic = USER_MAGIC;
                for (i = 0; i < NBANK; i++)
                    user[b].p[i].name[0] = 0;
            }
    }
}

static void save_all(void)               /* settings and patterns (a program goes through the save page) */
{
    int bad = 0;
    if (dirty_pat)
        bad |= pat_save();
    set.pattern = pat_now;
    bad |= plat_store_save(OBJ_SETTINGS, &set, sizeof set);
    if (!bad)
        dirty_pat = dirty_set = 0;
    app_say(bad ? "SAVE FAILED" : "SAVED", "");
}

static void save_program(void)
{
    program_t *p = user_at(ui.slot);
    program_t old = *p;
    uint32_t k;
    for (k = 0; k < 16u; k++)
        p->name[k] = ui.name[k];
    for (k = 14; k > 0 && p->name[k - 1u] == ' '; k--)
        p->name[k - 1u] = 0;
    p->name[14] = p->name[15] = 0;
    if (!p->name[0])
        p->name[0] = '-';
    for (k = 0; k < NPARAM; k++)
        p->p[k] = eng_p[k];
    ui.save = 0;
    if (plat_store_save(ui.slot >= NBANK ? OBJ_USER2 : OBJ_USER, &user[ui.slot / NBANK], sizeof user[0]) != 0) {
        *p = old;
        app_say("SAVE FAILED", "");
        touch_ui(7);
        return;
    }
    for (k = 0; k < 16u; k++)
        prog_name[k] = p->name[k];
    set.prog = (uint8_t)(NFACTORY + ui.slot);
    dirty_prog = 0;
    save_all();
    touch_ui(7);
}

void app_init(void)
{
    settings_load();
    eng_init();
    pat_load();
    set.prog = 0;                        /* always starts on F01 */
    prog_load(set.prog);
    settings_apply();
}

/* ---------------------------------------------------------------- sound --- */
static int32_t usb_lr[2u * APP_BLOCK];
static volatile uint8_t spk_off;         /* the speaker rests: the phone or computer has the sound */
static float out_gain, spk_gain = 1.0f;

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float l[CB], r[CB];
    uint32_t pkt, i, k;
    int port;
    float gain = (float)master_q12 * (8300000.0f / 4096.0f), spk = set.spk_auto && plat_usb_audio_rec() ? 0.0f : 1.0f;
    while (plat_midi_in(&pkt, &port))
        seq_midi(pkt);
    spk_off = spk == 0.0f;
    for (k = 0; k < n; k += CB) {
        seq_run();
        eng_render(l, r);
        for (i = 0; i < CB; i++) {
            float a, b;
            out_gain += (gain - out_gain) * 0.004f;
            spk_gain += (spk - spk_gain) * 0.002f;
            a = l[i] * out_gain;
            b = r[i] * out_gain;
            if (k + i < APP_BLOCK) {
                usb_lr[2u * (k + i)] = (int32_t)a;
                usb_lr[2u * (k + i) + 1u] = (int32_t)b;
            }
            lr[2u * (k + i)] = (int32_t)(a * spk_gain);
            lr[2u * (k + i) + 1u] = (int32_t)(b * spk_gain);
        }
    }
}
const int32_t *app_usb_capture(const int32_t *lr, uint32_t n) { (void)lr; (void)n; return usb_lr; }
void app_panic(void) { eng_panic(); }

/* ------------------------------------------------------------ recording --- */
static pattern_t *cur(void) { return &pat[pat_now & 7u]; }

static void step_put(step_t *s, uint32_t note, uint32_t vel)     /* one more note in a step */
{
    uint32_t i;
    for (i = 0; i < 4u; i++)
        if (s->note[i] == note)
            return;
    for (i = 0; i < 3u && s->note[i]; i++) {}
    s->note[i] = (uint8_t)note;
    s->vel = (uint8_t)vel;
    dirty_pat = 1;
}
static void step_clear(step_t *s)
{
    s->note[0] = s->note[1] = s->note[2] = s->note[3] = 0;
    s->len = 1;
    dirty_pat = 1;
}

static void rec_advance(void)
{
    ui.rec_step = (uint8_t)((ui.rec_step + 1u) % cur()->len);
    ui.bar = ui.rec_step / 16u;
    ui.nchord = 0;
    touch_ui(7);
}

static void rec_note(uint32_t k, uint32_t note, uint32_t vel)
{
    pattern_t *p = cur();
    ui.live_step[k] = -1;
    if (!ui.rec)
        return;
    if (seq_playing()) {                 /* live: the nearest step */
        float pos = seq_step_pos();
        uint32_t near = (uint32_t)(pos + 0.5f), st = near % p->len;
        step_t *s = &p->s[st];
        uint32_t j, others = 0;
        for (j = 0; j < NKEYS; j++)
            others |= j != k && (ui.keys >> j & 1u) && ui.live_step[j] == (int8_t)st;
        if (!others)
            step_clear(s);               /* a new chord replaces the step's */
        step_put(s, note, vel);
        if ((float)near > pos)
            seq_skip(st, (int32_t)note);
        ui.live_step[k] = (int8_t)st;
        ui.live_pos[k] = pos;
    } else {                             /* stopped: every key until all are up is one step */
        if (!ui.nchord)
            step_clear(&p->s[ui.rec_step]);
        step_put(&p->s[ui.rec_step], note, vel);
        ui.nchord++;
    }
    touch_ui(2);
}
static void rec_note_end(uint32_t k, uint32_t still_down)
{
    pattern_t *p = cur();
    if (ui.live_step[k] >= 0 && seq_playing()) {
        float held = seq_step_pos() - ui.live_pos[k];
        p->s[ui.live_step[k]].len = (uint8_t)clamp((int32_t)(held + 0.6f), 1, 32);
    }
    ui.live_step[k] = -1;
    if (ui.rec && !seq_playing() && ui.nchord && !still_down)
        rec_advance();
}

static void rec_knob(uint32_t id)        /* wave and cutoff moves go into the steps they pass, as the original's sequencer kept them */
{
    uint32_t w = id == P_CUT;
    if (!ui.rec || !seq_playing() || (id != P_WAVE && id != P_CUT))
        return;
    ui.knob_at[w] = plat_ms();
}
static void rec_knobs(void)              /* while a knob moves, and a moment after */
{
    uint32_t w, now = plat_ms();
    if (!ui.rec || !seq_playing())
        return;
    for (w = 0; w < 2u; w++) {
        int32_t st = (int32_t)((uint32_t)seq_step_pos() % cur()->len);
        if (!ui.knob_at[w] || now - ui.knob_at[w] > 350u)
            continue;
        if (w)
            cur()->s[st].cut = eng_p[P_CUT];
        else
            cur()->s[st].wave = eng_p[P_WAVE];
        dirty_pat = 1;
    }
}

/* ---------------------------------------------------------------- knobs --- */
static uint32_t steps_held(void)         /* SEQ: the held white keys as steps of the bar shown */
{
    static const uint8_t WK[16] = PLAT_WHITE_KEYS;
    uint32_t i, m = 0;
    if (page()->sect != S_SEQ)
        return 0;
    for (i = 0; i < 16u; i++)
        m |= (ui.keys >> WK[i] & 1u) << i;
    return m;
}

static uint32_t knob_id(uint32_t k)
{
    static const uint8_t STEP_K[4] = {X_NOTE, X_GATE, X_SWAVE, X_SCUT};
    return steps_held() ? STEP_K[k] : page()->k[k];
}

static int32_t accel(int32_t d, int32_t span)    /* a fast turn covers a long range */
{
    int32_t a = d < 0 ? -d : d;
    return span > 40 && a >= 3 ? d * 3 : span > 40 && a == 2 ? d * 2 : d;
}

static void knob_turn(uint32_t k, int32_t d)
{
    uint32_t id = knob_id(k), m = steps_held(), i, j;
    pattern_t *p = cur();
    if (id == NONE)
        return;
    if (id < NPARAM) {
        const pinfo_t *q = &PI[id];
        d = accel(d, (q->hi - q->lo) / q->step) * q->step;
        if (id >= P_SEMI1 && id <= P_SEMI8 && (ui.btn >> B_SEL & 1u)) {     /* SEL held: the eight move together */
            for (i = P_SEMI1; i <= P_SEMI8; i++)
                eng_p[i] = (int8_t)clamp(eng_p[i] + d, q->lo, q->hi);
        } else
            eng_p[id] = (int8_t)clamp(eng_p[id] + d, q->lo, q->hi);
        dirty_prog = 1;
        rec_knob(id);
        touch_ui(id == P_TABLE ? 7 : 6);
        return;
    }
    switch (id) {
    case X_TEMPO: p->bpm = (uint8_t)clamp(p->bpm + d, 40, 240); dirty_pat = 1; break;
    case X_SLEN: p->len = (uint8_t)clamp(p->len + d, 1, NSTEP); dirty_pat = 1; if (ui.bar * 16u >= p->len) ui.bar = (uint8_t)((p->len - 1u) / 16u); break;
    case X_SWING: p->swing = (uint8_t)clamp(p->swing + d, 0, 12); dirty_pat = 1; break;
    case X_PATTERN: pat_now = (uint8_t)clamp(pat_now + d, 0, NPAT - 1); set.pattern = pat_now; ui.bar = 0; dirty_set = 1; break;
    case X_SPK: set.spk_auto = d > 0; dirty_set = 1; break;
    case X_USB: set.usb_full = d > 0; dirty_set = 1; settings_apply(); break;
    case X_CLOCK: set.clock_auto = d > 0; dirty_set = 1; settings_apply(); break;
    case X_CHAN: set.channel = (uint8_t)clamp(set.channel + d, 0, 16); dirty_set = 1; settings_apply(); break;
    case X_TUNE: set.tune = (int8_t)clamp(set.tune + d, -50, 50); dirty_set = 1; settings_apply(); break;
    case X_STEPS: set.steps = (uint8_t)clamp(set.steps + (d > 0 ? 1 : -1), 0, 2); dirty_set = 1; settings_apply(); break;
    case X_TOL: set.tol = (uint8_t)clamp(set.tol + accel(d, 63), 0, 63); dirty_set = 1; settings_apply(); break;
    case X_BASIS: set.basis = (uint8_t)clamp(set.basis + accel(d, 63), 0, 63); dirty_set = 1; settings_apply(); break;
    case X_CURVE: set.curve = (int8_t)clamp(set.curve + d, -5, 5); dirty_set = 1; settings_apply(); break;
    default:                             /* a held step's own */
        for (i = 0; i < 16u; i++) {
            step_t *s = &p->s[ui.bar * 16u + i];
            if (!(m >> i & 1u))
                continue;
            if (id == X_NOTE) {
                for (j = 0; j < 4u; j++)
                    if (s->note[j])
                        s->note[j] = (uint8_t)clamp(s->note[j] + d, 12, 115);
            } else if (id == X_GATE)
                s->len = (uint8_t)clamp(s->len + d, 1, 32);
            else if (id == X_SWAVE)
                s->wave = (int8_t)clamp(s->wave + accel(d, 64), -1, 63);
            else
                s->cut = (int8_t)clamp(s->cut + accel(d, 64), -1, 63);
        }
        ui.steps_used |= m;
        dirty_pat = 1;
        break;
    }
    touch_ui(6);
}

static void knob_text(uint32_t k, const char **name, char *val, int32_t *pos)   /* pos 0..1000 along its range, -1 no bar */
{
    uint32_t id = knob_id(k), m = steps_held(), i;
    const pattern_t *p = cur();
    const step_t *s = 0;
    val[0] = 0;
    *pos = -1;
    *name = "";
    if (id == NONE)
        return;
    if (id < NPARAM) {
        *name = PI[id].name;
        value_text(id, eng_p[id], val);
        *pos = (eng_p[id] - PI[id].lo) * 1000 / (PI[id].hi - PI[id].lo);
        return;
    }
    for (i = 0; i < 16u && !s; i++)
        if (m >> i & 1u)
            s = &p->s[ui.bar * 16u + i];
    switch (id) {
    case X_TEMPO: *name = "TEMPO"; str_num(val, seq_external() ? (int32_t)(seq_bpm() + 0.5f) : p->bpm); *pos = (p->bpm - 40) * 5; break;
    case X_SLEN: *name = "LENGTH"; str_num(val, p->len); *pos = p->len * 1000 / (int32_t)NSTEP; break;
    case X_SWING: *name = "SWING"; str_num(val, 50 + p->swing * 25 / 12); str_cat(val, "%"); *pos = p->swing * 1000 / 12; break;
    case X_PATTERN: *name = "PATTERN"; str_num(val, pat_now + 1); *pos = pat_now * 1000 / 7; break;
    case X_SPK: *name = "SPEAKER"; str_cat(val, set.spk_auto ? "AUTO" : "ON"); break;
    case X_USB: *name = "USB LEVEL"; str_cat(val, set.usb_full ? "FULL" : "MASTER"); break;
    case X_CLOCK: *name = "CLOCK"; str_cat(val, set.clock_auto ? "AUTO" : "OWN"); break;
    case X_CHAN: *name = "MIDI CH"; if (set.channel) str_num(val, set.channel); else str_cat(val, "ALL"); break;
    case X_TUNE: *name = "TUNE"; if (set.tune > 0) str_cat(val, "+"); str_num(val, set.tune); str_cat(val, "ct"); *pos = (set.tune + 50) * 10; break;
    case X_STEPS: { static const char *const ST[] = {"FINE", "9 MS", "40 MS"}; *name = "TICKS"; str_cat(val, ST[set.steps % 3u]); break; }
    case X_TOL: *name = "TOLERANCE"; str_num(val, set.tol); *pos = set.tol * 1000 / 63; break;
    case X_BASIS: *name = "BASIS"; str_num(val, set.basis); *pos = set.basis * 1000 / 63; break;
    case X_CURVE: *name = "KEY FORCE"; if (set.curve > 0) str_cat(val, "+"); str_num(val, set.curve); *pos = (set.curve + 5) * 100; break;
    case X_NOTE: *name = "NOTE"; if (s && s->note[0]) note_text(val, s->note[0]); else str_cat(val, "--"); break;
    case X_GATE: *name = "GATE"; str_num(val, s ? s->len : 1); break;
    case X_SWAVE: *name = "WAVE"; if (s && s->wave >= 0) str_num(val, s->wave); else str_cat(val, "--"); break;
    case X_SCUT: *name = "CUTOFF"; if (s && s->cut >= 0) value_text(P_CUT, s->cut, val); else str_cat(val, "--"); break;
    default: break;
    }
}

/* ---------------------------------------------------------------- input --- */
static void go_section(uint32_t s)
{
    uint32_t i, at = ui.page;
    if (PAGE[at].sect == s)              /* again: its next page */
        at = at + 1u < NPAGE && PAGE[at + 1u].sect == s ? at + 1u : NONE;
    else
        at = NONE;
    if (at == NONE)
        for (at = i = 0; i < NPAGE; i++)
            if (PAGE[i].sect == s) {
                at = i;
                break;
            }
    ui.page = (uint8_t)at;
    touch_ui(7);
}

static void save_page(int on)
{
    uint32_t i;
    ui.save = (uint8_t)on;
    if (on) {
        ui.slot = 0;
        if (set.prog >= NFACTORY)
            ui.slot = (uint8_t)(set.prog - NFACTORY);
        else
            for (i = 0; i < NUSER; i++)
                if (!user_at(i)->name[0]) {
                    ui.slot = (uint8_t)i;
                    break;
                }
        for (i = 0; i < 14u && prog_name[i]; i++)
            ui.name[i] = prog_name[i];
        for (; i < 14u; i++)
            ui.name[i] = ' ';
        ui.name[14] = ui.name[15] = 0;
        ui.cursor = 0;
    }
    touch_ui(7);
}

static void keys_release(void)           /* every note the keys hold */
{
    uint32_t k;
    for (k = 0; k < NKEYS; k++)
        if (ui.sent[k]) {
            seq_send(SQ_OFF, ui.sent[k], 0);
            plat_midi_out(0x08u | 0x80u << 8 | (uint32_t)ui.sent[k] << 16);
            ui.sent[k] = 0;
        }
}

static void step_toggle(uint32_t i)      /* SEQ: a step key let go without a knob turned */
{
    step_t *s = &cur()->s[ui.bar * 16u + i];
    uint32_t j;
    if (s->note[0])
        step_clear(s);
    else {
        step_clear(s);
        for (j = 0; j < 4u && j < ui.nlast; j++)
            step_put(s, ui.last[j], ui.last_vel);
        if (!ui.nlast)
            step_put(s, 48, 100);
    }
    if (ui.bar * 16u + i >= cur()->len) {
        cur()->len = (uint8_t)((ui.bar + 1u) * 16u);
        app_say("LENGTH", ui.bar == 0 ? "16" : ui.bar == 1 ? "32" : ui.bar == 2 ? "48" : "64");
    }
}

static void press(uint32_t b, uint32_t held)
{
    uint32_t s;
    char t[8];
    if (ui.save) {
        if (b == B_SAVE)
            save_program();
        else
            save_page(0);
        return;
    }
    switch (b) {
    case B_OCTDN: case B_OCTUP:
        if (held >> B_OCTDN & held >> B_OCTUP & 1u) {     /* both: silence, and the first one's step taken back */
            if (page()->sect == S_SEQ)
                ui.bar = ui.was_bar;
            else
                set.octave = ui.was_oct;
            seq_send(SQ_PANIC, 0, 0);
            touch_ui(7);
            app_say("ALL NOTES OFF", "");
            return;
        }
        ui.was_bar = ui.bar;
        ui.was_oct = set.octave;
        if (page()->sect == S_SEQ) {
            ui.bar = (uint8_t)clamp(ui.bar + (b == B_OCTUP ? 1 : -1), 0, 3);
            touch_ui(6);
            return;
        }
        keys_release();
        set.octave = (int8_t)clamp(set.octave + (b == B_OCTUP ? 1 : -1), -3, 3);
        dirty_set = 1;
        t[0] = 0;
        if (set.octave > 0) str_cat(t, "+");
        str_num(t, set.octave);
        app_say("OCTAVE", t);
        return;
    case B_PLAY:
        seq_send(seq_playing() ? SQ_STOP : SQ_PLAY, 0, 0);
        ui.nchord = 0;
        touch_ui(7);
        return;
    case B_REC:
        ui.rec ^= 1u;
        ui.rec_step = 0;
        ui.nchord = 0;
        ui.knob_at[0] = ui.knob_at[1] = 0;
        if (ui.rec && !seq_playing())
            app_say("STEP REC", "PLAY NOTES");
        else
            app_say("REC", ui.rec ? "ON" : "OFF");
        touch_ui(7);
        return;
    case B_SAVE:
        if (page()->sect == S_SEQ || page()->sect == S_GLO)
            save_all();
        else
            save_page(1);
        return;
    case B_SEL:
        if (ui.rec && !seq_playing()) {  /* step recording: a rest */
            step_clear(&cur()->s[ui.rec_step]);
            rec_advance();
            return;
        }
        if (page()->sect == S_SEQ) {     /* twice: an empty pattern */
            if (plat_ms() < ui.clear_until) {
                uint32_t f = plat_lock(), bpm = cur()->bpm;
                seq_clear(cur());
                cur()->bpm = (uint8_t)bpm;
                plat_unlock(f);
                dirty_pat = 1;
                ui.clear_until = 0;
                ui.bar = 0;
                app_say("PATTERN", "CLEARED");
            } else {
                ui.clear_until = plat_ms() + 1500u;
                app_say("CLEAR?", "SEL AGAIN");
            }
            touch_ui(6);
            return;
        }
        break;
    default: break;
    }
    for (s = 0; s < NSECT; s++)
        if (SECT_BTN[s] == b) {
            if (s == S_SEQ)
                keys_release();
            go_section(s);
        }
}

static void input(void)
{
    static const uint8_t WK[16] = PLAT_WHITE_KEYS, BK[11] = PLAT_BLACK_KEYS;
    uint32_t keys, btn = plat_buttons(), k, seq_keys = page()->sect == S_SEQ && !ui.save, lit = 0, dim = 0, b;
    int32_t e;
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k, i;
        if ((keys & bit) && !(ui.keys & bit)) {
            uint32_t vel = touch_vel(k);
            int32_t note = 53 + (int32_t)k + 12 * set.octave;
            if (seq_keys) {
                for (i = 0; i < 4u; i++)
                    if (BK[i] == k) {
                        ui.bar = (uint8_t)i;
                        touch_ui(6);
                    }
                touch_ui(4);
                ui.keys |= bit;
                continue;
            }
            if (note < 12 || note > 120)
                continue;
            if (!(keys & ui.keys))       /* a new chord */
                ui.nlast = 0;
            if (ui.nlast < 4u)
                ui.last[ui.nlast++] = (uint8_t)note;
            ui.last_vel = (uint8_t)vel;
            ui.sent[k] = (uint8_t)note;
            ui.prs[k] = 0;
            seq_send(SQ_ON, (uint32_t)note, vel);
            plat_midi_out(0x09u | 0x90u << 8 | (uint32_t)note << 16 | vel << 24);
            ui.keys |= bit;
            rec_note(k, (uint32_t)note, vel);
            touch_ui(1);
        } else if (!(keys & bit) && (ui.keys & bit)) {
            ui.keys &= ~bit;
            if (ui.sent[k]) {
                seq_send(SQ_OFF, ui.sent[k], 0);
                plat_midi_out(0x08u | 0x80u << 8 | (uint32_t)ui.sent[k] << 16);
                ui.sent[k] = 0;
                rec_note_end(k, keys);
            } else if (seq_keys)
                for (i = 0; i < 16u; i++)
                    if (WK[i] == k) {
                        if (!(ui.steps_used >> i & 1u))
                            step_toggle(i);
                        ui.steps_used &= ~(1u << i);
                        touch_ui(6);
                    }
        } else if ((keys & bit) && ui.sent[k] && touch_pressure(k) != ui.prs[k]) {
            ui.prs[k] = touch_pressure(k);
            seq_send(SQ_PRESS, ui.sent[k], ui.prs[k]);
        }
    }
    for (b = 0; b < NB; b++)
        if ((btn >> b & 1u) && !(ui.btn >> b & 1u))
            press(b, btn);
    ui.btn = btn;
    for (k = 0; k < 4u; k++)
        if ((e = plat_enc(EN_K1 + (int)k)) != 0) {
            if (!ui.save)
                knob_turn(k, e);
            else {
                if (k == 0)
                    ui.slot = (uint8_t)clamp(ui.slot + e, 0, NUSER - 1);
                else if (k == 1)
                    ui.cursor = (uint8_t)clamp(ui.cursor + e, 0, 13);
                else if (k == 2) {
                    static const char SET[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.";
                    int32_t at = 0, n = (int32_t)sizeof SET - 1;
                    while (SET[at] && SET[at] != ui.name[ui.cursor])
                        at++;
                    ui.name[ui.cursor] = SET[((at % n) + e % n + n) % n];
                }
                touch_ui(7);
            }
        }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        if (ui.save) {
            ui.slot = (uint8_t)clamp(ui.slot + e, 0, NUSER - 1);
            touch_ui(7);
        } else {
            uint32_t n = (uint32_t)clamp((int32_t)set.prog + e, 0, NPROG - 1);
            if (n != set.prog)
                prog_load(n);
        }
    }
    if ((e = plat_enc(EN_ALGO)) != 0 && !ui.save) {
        if (page()->sect == S_SEQ) {
            pat_now = (uint8_t)clamp(pat_now + e, 0, NPAT - 1);
            set.pattern = pat_now;
            dirty_set = 1;
        } else {
            eng_p[P_TABLE] = (int8_t)clamp(eng_p[P_TABLE] + e, 0, NTABLES - 1);
            dirty_prog = 1;
            app_say("TABLE", TABLE_NAME[eng_p[P_TABLE]]);
        }
        touch_ui(7);
    }
    if ((e = plat_enc(EN_SELECT)) != 0 && !ui.save) {
        if (page()->sect == S_SEQ || PAGE[clamp(ui.page + e, 0, NPAGE - 1)].sect == S_SEQ)
            keys_release();
        ui.page = (uint8_t)clamp(ui.page + e, 0, NPAGE - 1);
        touch_ui(7);
    }
    rec_knobs();
    /* the lights */
    for (k = 0, b = 0; k < NSECT; k++)
        if (page()->sect == k)
            lit |= 1u << SECT_BTN[k];
    if (eng_p[P_ARPMODE])
        lit |= 1u << B_ARP;
    if (ui.rec)
        lit |= 1u << B_REC;
    if (dirty_prog | dirty_pat | dirty_set | ui.save)
        lit |= 1u << B_SAVE;
    if (seq_playing())
        lit |= ui.rec ? 1u << B_PLAY : LED_PLAY_GREEN;
    if (seq_keys) {
        const pattern_t *p = cur();
        uint32_t st = seq_playing() ? (uint32_t)seq_step_pos() % p->len : NONE;
        for (k = 0; k < 16u; k++) {
            uint32_t at = ui.bar * 16u + k;
            if (at == st)
                b |= (p->s[at].note[0] ? 0u : 1u) << WK[k], dim |= (p->s[at].note[0] ? 1u : 0u) << WK[k];
            else if (p->s[at].note[0] && at < p->len)
                b |= 1u << WK[k];
        }
        b |= 1u << BK[ui.bar];
    } else
        b = keys;
    plat_lights(lit, b, ~lit & ((1u << NB) - 1u), dim, 1);
}
void app_input_only(void) { input(); }

/* --------------------------------------------------------------- screen --- */
#define BG RGB(5, 12, 44)
#define PANEL RGB(12, 26, 78)
#define LINE RGB(38, 64, 142)
#define MID RGB(104, 140, 214)
#define TXT RGB(190, 212, 255)
#define HOT RGB(255, 92, 76)
#define SUN RGB(255, 200, 96)
#define ICE RGB(120, 215, 255)

static void text_mid(int32_t x, int32_t y, int32_t w, const felucca_font_t *f, const char *s, uint16_t c) { cv_text(x + (w - text_w(f, s)) / 2, y, f, s, c); }

static void draw_header(void)
{
    char t[24];
    int32_t x;
    cv_begin(240, 30, BG);
    cv_rect(0, 29, 240, 1, LINE);
    if (plat_ms() < ui.msg_until) {
        x = cv_text(8, 7, &FONT_B, ui.msg[0], RGB(255, 255, 255));
        cv_text(x + 8, 7, &FONT_B, ui.msg[1], ICE);
    } else {
        prog_tag(set.prog, t);
        if (dirty_prog)
            str_cat(t, "*");
        x = cv_text(8, 8, &FONT_XS, t, MID);
        cv_text(x + 7, 7, &FONT_B, prog_name, RGB(255, 255, 255));
        x = 232;
        if (seq_playing()) {
            int32_t i;
            for (i = 0; i < 5; i++)
                cv_line(x - 8 + i * 2, 9 + i, x - 8 + i * 2, 19 - i, ui.rec ? HOT : ICE);
            x -= 16;
        } else if (ui.rec) {
            cv_rect(x - 8, 10, 8, 8, HOT);
            x -= 16;
        }
        if (seq_external()) {
            cv_text(x - text_w(&FONT_XS, "EXT"), 8, &FONT_XS, "EXT", SUN);
            x -= text_w(&FONT_XS, "EXT") + 7;
        }
        if (spk_off)
            cv_text(x - text_w(&FONT_XS, "USB"), 8, &FONT_XS, "USB", ICE);
    }
    cv_blit(0, 0);
}

static void draw_knobs(void)
{
    int32_t k;
    char v[16];
    const char *name;
    int32_t pos;
    cv_begin(240, 56, PANEL);
    cv_rect(0, 0, 240, 1, LINE);
    for (k = 0; k < 4; k++) {
        int32_t x = k * 60;
        if (k)
            cv_rect(x, 6, 1, 44, LINE);
        if (ui.save) {
            static const char *const N[4] = {"SLOT", "MOVE", "LETTER", ""};
            name = N[k];
            v[0] = 0;
            pos = -1;
            if (k == 0) { str_cat(v, "U"); str_num2(v, ui.slot + 1u); }
            if (k == 1) str_num(v, ui.cursor + 1);
            if (k == 2) { v[0] = ui.name[ui.cursor] == ' ' ? '_' : ui.name[ui.cursor]; v[1] = 0; }
        } else
            knob_text((uint32_t)k, &name, v, &pos);
        text_mid(x, 6, 60, &FONT_T, name, MID);
        text_mid(x, 21, 60, text_w(&FONT_B, v) > 56 ? &FONT_XS : &FONT_B, v, RGB(255, 255, 255));
        if (pos >= 0) {
            cv_rect(x + 8, 43, 44, 3, LINE);
            cv_rect(x + 8, 43, 44 * pos / 1000, 3, ICE);
            cv_rect(x + 7 + 44 * pos / 1000, 41, 2, 7, RGB(255, 255, 255));
        }
    }
    cv_blit(0, 184);
}

static uint16_t shade(int32_t i, int32_t n)      /* from deep blue to ice */
{
    int32_t f = i * 256 / n;
    return RGB((uint32_t)(24 + (70 * f >> 8)), (uint32_t)(46 + (124 * f >> 8)), (uint32_t)(116 + (120 * f >> 8)));
}

/* the table as a landscape: every fourth wave, the far ones first, and the wave that sounds in white */
static void draw_waves(void)
{
    int32_t slot = eng_slot(), i, j, up = slot >= 64, at = slot & 63, px, py;
    int8_t w[64];
    char t[24];
    for (i = 15; i >= 0; i--) {
        int32_t s = i * 4 + (i == 15 ? 3 : 0), x0 = 14 + i * 5, y0 = 126 - i * 5;
        eng_wave((uint32_t)eng_p[P_TABLE], (s + up * 64) * 16, w);
        px = x0;
        py = y0;
        for (j = 1; j < 128; j += 2) {
            int32_t v = j < 64 ? w[j] : -w[127 - j], x = x0 + j * 137 / 128, y = y0 - v * 15 / 128;
            cv_line(px, py, x, y, shade(15 - i, 16));
            px = x;
            py = y;
        }
    }
    {
        int32_t x0 = 14 + at * 5 / 4, y0 = 126 - at * 5 / 4;
        eng_wave((uint32_t)eng_p[P_TABLE], slot * 16, w);
        px = x0;
        py = y0;
        for (j = 1; j < 128; j++) {
            int32_t v = j < 64 ? w[j] : -w[127 - j], x = x0 + j * 137 / 128, y = y0 - v * 15 / 128;
            cv_line(px, py, x, y, RGB(255, 255, 255));
            cv_line(px, py + 1, x, y + 1, ICE);
            px = x;
            py = y;
        }
    }
    t[0] = 0;
    str_num2(t, (uint32_t)eng_p[P_TABLE]);
    str_cat(t, " ");
    str_cat(t, up ? "UPPER WAVES" : TABLE_NAME[eng_p[P_TABLE]]);
    cv_text(10, 22, &FONT_S, t, ICE);
    if (page()->k[0] == P_WAVE && eng_p[P_E1WAVE]) {      /* how far envelope 1 goes */
        int32_t from = eng_p[P_WAVE], to = from + eng_p[P_E1WAVE] * 63 / 62, u = eng_p[P_UPPER], end = u == 2 && from < 60 ? 59 : 63;
        t[0] = 0;
        str_cat(t, "ENV1: ");
        str_num(t, from);
        str_cat(t, " TO ");
        str_num(t, to > end ? end : to);
        if (to > 63 && u != 2)
            str_cat(t, u ? ", THEN TABLE" : ", THEN UPPER");
        cv_text(10, 36, &FONT_XS, t, to > 59 && u != 2 ? RGB(255, 170, 60) : MID);
    }
    t[0] = 0;
    str_num2(t, (uint32_t)at);
    cv_text(232 - text_w(&FONT_M, t), 6, &FONT_M, t, RGB(255, 255, 255));
}

/* the start: a table (01, the update screen's) rises out of flat lines, wave after wave, a white one runs over it, and it stands
 * where the PLAY page has its own. The synth plays from the first moment; any button or knob, or a key, ends it. */
#define INTRO_MS 2100
static uint32_t intro_t0;
static uint8_t intro_on;
static uint16_t blend(uint32_t c, int32_t f)     /* the ground .. c, f of 256 */
{
    int32_t r = (int32_t)(c >> 16 & 255u), g = (int32_t)(c >> 8 & 255u), b = (int32_t)(c & 255u);
    f = f < 0 ? 0 : f > 256 ? 256 : f;
    return RGB((uint32_t)(5 + ((r - 5) * f >> 8)), (uint32_t)(12 + ((g - 12) * f >> 8)), (uint32_t)(44 + ((b - 44) * f >> 8)));
}
static void draw_intro(int32_t ms)
{
    int8_t w[64];
    int32_t band, i, j, scan = (ms - 700) * 16 / 1000;      /* the white wave: front to back in a second */
    for (band = 0; band < 5; band++) {
        cv_begin(240, 48, BG);
        cv_oy = -band * 48;
        for (i = 15; i >= 0; i--) {
            int32_t x0 = 14 + i * 5, y0 = 156 - i * 5, px, py, up = (ms - i * 45) * 256 / 420, lit;
            uint16_t c;
            if (y0 + 24 < band * 48 || y0 - 24 >= band * 48 + 48)
                continue;
            up = up < 0 ? 0 : up > 256 ? 256 : up;
            up = up * (512 - up) >> 8;                       /* fast, then slower */
            lit = scan == i && ms >= 700;
            c = lit ? RGB(255, 255, 255) : up ? shade(15 - i, 16) : LINE;
            eng_wave(1u, (i * 4 + (i == 15 ? 3 : 0)) * 16, w);
            px = x0;
            py = y0;
            for (j = 1; j < 128; j += 2) {
                int32_t v = j < 64 ? w[j] : -w[127 - j], x = x0 + j * 137 / 128, y = y0 - v * 15 * up / (128 * 256);
                cv_line(px, py, x, y, c);
                if (lit)
                    cv_line(px, py + 1, x, y + 1, ICE);
                px = x;
                py = y;
            }
        }
        text_mid(0, 22, 240, &FONT_L, "SCAN-8", blend(0xFFFFFFu, (ms - 100) * 256 / 500));
        text_mid(0, 186, 240, &FONT_XS, "WAVETABLE SYNTHESIZER", blend(0x688CD6u, (ms - 600) * 256 / 500));
        cv_oy = 0;
        cv_blit(0, (uint32_t)band * 48u);
        if (intro_on)                    /* (the boot screen comes before there is a panel to read) */
            input();
    }
}
void app_splash(void)                    /* at power-on, before the sound is up */
{
    lcd_fill(0, 0, 240, 240, BG);
    draw_intro(0);
}

static void thick(int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    cv_line(x0, y0, x1, y1, ICE);
    cv_line(x0, y0 + 1, x1, y1 + 1, ICE);
}
static void draw_env(uint32_t a, int which)      /* its straight lines, the times they take, and where the newest voice is */
{
    static const char *const NM[4] = {"A ", "D ", "", "R "};
    int32_t x = 14, xa, xd, xr, i, y0 = 126, h = 80, ys;
    float e = eng_env(which);
    uint32_t k;
    ys = which == 3 ? y0 : y0 - eng_p[a + 2u] * h / (which == 1 ? 62 : 63);
    xa = x + eng_p[a] * 50 / 63;
    xd = xa + 6 + eng_p[a + 1u] * 54 / 63;
    xr = xd + (which == 3 ? 0 : 34);
    cv_line(8, y0 + 2, 232, y0 + 2, LINE);
    for (i = 0; i < 4; i++)
        cv_line(8, y0 - i * h / 4 - 20, 232, y0 - i * h / 4 - 20, PANEL);
    thick(x, y0, xa, y0 - h);
    thick(xa, y0 - h, xd, ys);
    if (which != 3) {
        thick(xd, ys, xr, ys);
        thick(xr, ys, xr + 6 + eng_p[a + 3u] * 56 / 63, y0);
    }
    for (k = 0; k < (which == 3 ? 2u : 4u); k++) {
        char t[16];
        if (k == 2u)
            continue;
        t[0] = 0;
        str_cat(t, NM[k]);
        time_text(t, k ? eng_decay_s(eng_p[a + k]) : eng_attack_s(eng_p[a]));
        cv_text(12 + (int32_t)(k == 3u ? 2u : k) * 72, 134, &FONT_XS, t, MID);
    }
    if (e > 0.001f) {
        int32_t y = y0 - (int32_t)(e * (float)h);
        cv_rect(222, y, 10, y0 - y, SUN);
    }
    cv_rect(222, y0 - h, 10, 1, LINE);
}

static void draw_filter(void)
{
    float fc = (float)eng_p[P_CUT] * (10.0f / 63.0f), k = 4.35f * (float)eng_p[P_RES] / 60.0f;
    char t[16];
    int32_t x, py = 0;
    for (x = 1; x < 10; x++)
        cv_rect(8 + x * 224 / 10, 40, 1, 100, PANEL);
    cv_rect(8, 80, 224, 1, PANEL);
    for (x = 0; x < 224; x += 2) {
        float w = fm_exp2f((float)x * (10.0f / 224.0f) - fc), w2 = w * w, re, im, m;
        int32_t y;
        re = 1.0f - 6.0f * w2 + w2 * w2 + k;     /* (1 + jw)^4 + k */
        im = 4.0f * w - 4.0f * w2 * w;
        m = 1.0f / (re * re + im * im + 1e-9f);
        y = 80 - (int32_t)(fm_log2f(m + 1e-12f) * 0.5f * 6.02f * 1.3f);
        y = clamp(y, 38, 141);
        if (x) {
            cv_line(8 + x - 2, py, 8 + x, y, ICE);
            cv_line(8 + x - 2, py + 1, 8 + x, y + 1, ICE);
            if (y < 140)
                cv_line(8 + x, y + 3, 8 + x, 140, PANEL);
        }
        py = y;
    }
    cv_rect(8, 141, 224, 1, LINE);
    t[0] = 0;
    hz_text(t, eng_cut_hz(eng_p[P_CUT]));
    cv_text(10, 22, &FONT_S, t, ICE);
}

static void draw_lfo(void)
{
    int32_t x, py = 90, y;
    char t[16];
    t[0] = 0;
    hz_text(t, eng_lfo_hz(eng_p[P_LRATE]));
    cv_text(10, 22, &FONT_S, t, ICE);
    cv_rect(8, 90, 224, 1, LINE);
    for (x = 0; x < 224; x += 2) {
        float p = (float)(x % 112) / 112.0f, v;
        switch (eng_p[P_LSHAPE]) {
        case 0: v = p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p; break;
        case 1: v = 1.0f - 2.0f * p; break;
        case 2: v = 2.0f * p - 1.0f; break;
        default: v = p < 0.5f ? 1.0f : -1.0f; break;
        }
        y = 90 - (int32_t)(v * 38.0f);
        if (x) {
            cv_line(8 + x - 2, py, 8 + x, y, ICE);
            cv_line(8 + x - 2, py + 1, 8 + x, y + 1, ICE);
        }
        py = y;
    }
}

static void draw_seq(void)
{
    const pattern_t *p = cur();
    uint32_t i, st = seq_playing() ? (uint32_t)seq_step_pos() % p->len : NONE, m = steps_held();
    char t[8];
    for (i = 0; i < 4u; i++) {           /* the bars: the whole pattern small */
        uint32_t j;
        int32_t x = 8 + (int32_t)i * 57;
        cv_rect(x, 26, 53, 9, i == ui.bar ? LINE : PANEL);
        for (j = 0; j < 16u; j++) {
            uint32_t at = i * 16u + j;
            if (at == st)
                cv_rect(x + 2 + (int32_t)j * 3, 27, 2, 7, RGB(255, 255, 255));
            else if (p->s[at].note[0])
                cv_rect(x + 2 + (int32_t)j * 3, 28, 2, 5, at < p->len ? ICE : LINE);
        }
    }
    for (i = 0; i < 16u; i++) {
        uint32_t at = ui.bar * 16u + i, inside = at < p->len;
        const step_t *s = &p->s[at];
        int32_t x = 8 + (int32_t)(i & 7u) * 28, y = 42 + (int32_t)(i >> 3) * 54, j;
        int here = at == st || (ui.rec && !seq_playing() && at == ui.rec_step);
        uint16_t bg = m >> i & 1u ? SUN : here ? (ui.rec ? HOT : RGB(255, 255, 255)) : s->note[0] ? RGB(40, 104, 190) : PANEL;
        cv_rect(x, y, 26, 48, inside ? bg : BG);
        if (!inside)
            cv_rect(x, y, 26, 1, PANEL);
        if (!(i & 3u))
            cv_rect(x, y + 50, 26, 1, LINE);
        if (s->note[0]) {
            uint16_t c = here || (m >> i & 1u) ? BG : inside ? RGB(255, 255, 255) : LINE;
            note_text(t, s->note[0]);
            text_mid(x, y + 2, 26, &FONT_T, t, c);
            for (j = 1; j < 4; j++)
                if (s->note[j])
                    cv_rect(x + 2 + j * 6, y + 17, 4, 2, c);
            if (s->len > 1)
                cv_rect(x + 2, y + 21, 22 * (s->len > 8 ? 8 : s->len) / 8, 2, c);
        }
        if (s->wave >= 0)
            cv_rect(x + 5, y + 46 - s->wave * 20 / 63, 6, 1 + s->wave * 20 / 63, here ? BG : ICE);
        if (s->cut >= 0)
            cv_rect(x + 15, y + 46 - s->cut * 20 / 63, 6, 1 + s->cut * 20 / 63, here ? BG : SUN);
    }
}

static void draw_codes(void)             /* the original's display codes, and what they mean */
{
    int32_t i;
    for (i = 0; i < 4; i++) {
        uint32_t id = page()->k[i];
        char t[16];
        if (id >= NPARAM)
            continue;
        t[0] = 0;
        str_cat(t, PI[id].name);
        cv_text(10, 34 + i * 29, id >= P_SEMI1 && id <= P_SEMI8 ? &FONT_S : &FONT_B, t, ICE);
        value_text(id, eng_p[id], t);
        cv_text(id >= P_SEMI1 && id <= P_SEMI8 ? 80 : 74 - text_w(&FONT_B, t) / 2, 34 + i * 29, &FONT_B, t, RGB(255, 255, 255));
        cv_text(id >= P_SEMI1 && id <= P_SEMI8 ? 116 : 100, 37 + i * 29, &FONT_XS, id >= P_SEMI1 && id <= P_SEMI8 ? "SEMITONES" : help(id, eng_p[id]), TXT);
    }
}

static void draw_text_page(void)
{
    char t[32];
    if (page()->k[0] == X_STEPS) {
        static const char *const A[3] = {"SMOOTH ENVELOPES", "STEPS OF 9 MS, 8 BITS", "STEPS OF 40 MS, 8 BITS"};
        cv_text(10, 34, &FONT_XS, "TICKS", ICE);
        cv_text(80, 34, &FONT_XS, A[set.steps % 3u], TXT);
        cv_text(10, 62, &FONT_XS, "TOLERANCE", ICE);
        cv_text(80, 62, &FONT_XS, "HOW UNLIKE THE EIGHT", TXT);
        cv_text(80, 76, &FONT_XS, "FILTERS AND VCAS ARE", TXT);
        cv_text(10, 104, &FONT_XS, "BASIS", ICE);
        cv_text(80, 104, &FONT_XS, "VOICES 1 3 5 7 LEFT,", TXT);
        cv_text(80, 118, &FONT_XS, "2 4 6 8 RIGHT", TXT);
        return;
    }
    if (page()->k[0] == X_TUNE) {
        cv_text(10, 34, &FONT_M, "SCAN-8", RGB(255, 255, 255));
        cv_text(10, 64, &FONT_XS, "VERSION " APP_VERSION, MID);
        t[0] = 0;
        str_cat(t, "SOUND LOAD ");
        str_num(t, (int32_t)plat_cpu_pct());
        str_cat(t, "%   DROPS ");
        str_num(t, (int32_t)plat_xruns());
        cv_text(10, 82, &FONT_XS, t, MID);
        cv_text(10, 108, &FONT_XS, "OCT- AND OCT+: ALL NOTES OFF", MID);
        return;
    }
    cv_text(10, 36, &FONT_B, set.spk_auto ? "SPEAKER RESTS" : "SPEAKER ALWAYS ON", RGB(255, 255, 255));
    cv_text(10, 56, &FONT_XS, set.spk_auto ? "WHILE A PHONE OR COMPUTER" : "", MID);
    cv_text(10, 72, &FONT_XS, set.spk_auto ? "TAKES THE SOUND OVER USB" : "", MID);
    cv_text(10, 98, &FONT_XS, "USB NOW", MID);
    cv_text(80, 98, &FONT_XS, plat_usb_audio_rec() ? "TAKING SOUND" : "NOT LISTENING", plat_usb_audio_rec() ? ICE : TXT);
    cv_text(10, 116, &FONT_XS, "CLOCK NOW", MID);
    t[0] = 0;
    str_cat(t, seq_external() ? "OUTSIDE " : "OWN ");
    str_num(t, (int32_t)(seq_bpm() + 0.5f));
    cv_text(80, 116, &FONT_XS, t, seq_external() ? SUN : TXT);
}

/* 240 x 154, in bands: the panel takes ~7 ms for all of it, and the keys are read between them */
#define BANDS 3
#define BAND_H 52
static void draw_view(void)
{
    int32_t band;
    for (band = 0; band < BANDS; band++) {
        const page_t *p = page();
        uint32_t i, n = 0, at = 0;
        cv_begin(240, band == BANDS - 1 ? 154 - BAND_H * (BANDS - 1) : BAND_H, BG);
        cv_oy = -band * BAND_H;
        if (ui.save) {
            char t[8];
            cv_text(10, 8, &FONT_B, "SAVE SOUND AS", ICE);
            for (i = 0; i < 14u; i++) {
                char c[2] = {ui.name[i], 0};
                int32_t x = 9 + (int32_t)i * 16;
                cv_rect(x, 40, 14, 26, i == ui.cursor ? LINE : PANEL);
                text_mid(x, 45, 14, &FONT_B, c, RGB(255, 255, 255));
            }
            t[0] = 0;
            str_cat(t, "U");
            str_num2(t, ui.slot + 1u);
            cv_text(10, 84, &FONT_B, t, RGB(255, 255, 255));
            cv_text(48, 86, &FONT_XS, user_at(ui.slot)->name[0] ? user_at(ui.slot)->name : "EMPTY", user_at(ui.slot)->name[0] ? HOT : MID);
            cv_text(10, 112, &FONT_XS, "SAVE: KEEP IT HERE", TXT);
            cv_text(10, 128, &FONT_XS, "ANY OTHER BUTTON: BACK", MID);
        } else {
            for (i = 0; i < NPAGE; i++)
                if (PAGE[i].sect == p->sect) {
                    if (i == ui.page)
                        at = n;
                    n++;
                }
            cv_text(10, 6, &FONT_XS, p->title, MID);
            if (n > 1u && p->view != V_WAVES)
                for (i = 0; i < n; i++)
                    cv_rect(230 - (int32_t)(n - i) * 9 + 4, 11, 6, 3, i == at ? RGB(255, 255, 255) : LINE);
            else if (n > 1u)
                for (i = 0; i < n; i++)
                    cv_rect(14 + text_w(&FONT_XS, p->title) + (int32_t)i * 9, 11, 6, 3, i == at ? RGB(255, 255, 255) : LINE);
            switch (p->view) {
            case V_WAVES: draw_waves(); break;
            case V_FILTER: draw_filter(); break;
            case V_ENV1: draw_env(P_A1, 1); break;
            case V_ENV2: draw_env(P_A2, 2); break;
            case V_ENV3: draw_env(P_A3, 3); break;
            case V_LFO: draw_lfo(); break;
            case V_SEQ: draw_seq(); break;
            case V_CODES: draw_codes(); break;
            default: draw_text_page(); break;
            }
        }
        cv_oy = 0;
        cv_blit(0, 30u + (uint32_t)band * BAND_H);
        input();
    }
}

static void speak(void)                  /* a screen reader that starts listening, or asks: the whole screen */
{
    char t[120], v[16];
    const char *name;
    int32_t pos, k;
    if (ann_on() && ann_where()) {
        t[0] = 0;
        str_cat(t, prog_name);
        str_cat(t, ". ");
        str_cat(t, page()->title);
        for (k = 0; k < 4; k++) {
            knob_text((uint32_t)k, &name, v, &pos);
            if (name[0]) {
                str_cat(t, ". ");
                str_cat(t, name);
                str_cat(t, " ");
                str_cat(t, v);
            }
        }
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

void app_ui_init(void)
{
    uint32_t k;
    for (k = 0; k < NKEYS; k++)
        ui.live_step[k] = -1;
    touch_on(1);
    intro_on = 1;
    intro_t0 = plat_ms();
    ui.redraw = 0;
}

void app_frame(void)
{
    static uint32_t last_view, seen;
    uint32_t now = plat_ms(), s;
    input();
    speak();
    if (intro_on) {
        int32_t ms = (int32_t)(now - intro_t0);
        if (ms < INTRO_MS && !ui.redraw && !ui.keys && !ui.btn && !ui.msg_until) {
            draw_intro(ms);
            return;
        }
        intro_on = 0;
        touch_ui(7);
    }
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        touch_ui(1);
    }
    s = (uint32_t)seq_playing() | (uint32_t)seq_external() << 1 | (uint32_t)spk_off << 2;
    if (s != (seen & 7u)) {              /* started, stopped, the clock or the USB listener came or went */
        seen = s;
        touch_ui(7);
    }
    if (now - last_view >= 33u) {        /* what moves by itself, 30 times a second */
        static int32_t sl = -1;
        static uint32_t stp, e_last;
        uint32_t v = page()->view;
        if (v == V_WAVES && eng_slot() != sl) {
            sl = eng_slot();
            touch_ui(2);
        }
        if (v == V_SEQ && seq_playing() && (uint32_t)seq_step_pos() != stp) {
            stp = (uint32_t)seq_step_pos();
            touch_ui(2);
        }
        if (v >= V_ENV1 && v <= V_ENV3) {
            uint32_t e = (uint32_t)(eng_env((int)(v - V_ENV1) + 1) * 92.0f);
            if (e != e_last) {
                e_last = e;
                touch_ui(2);
            }
        }
        if (v == V_TEXT && now - last_view >= 500u)
            touch_ui(2);
        if (ui.redraw & 2u)
            last_view = now;
    }
    /* The settings keep themselves, once nothing has been played or turned for 3 s: writing the flash holds the main
     * loop for some 40 ms, which must never fall between a finger and its note. Patterns and sounds: SAVE. */
    {
        static uint32_t busy_at;
        if (ui.keys || ui.btn || !dirty_set || seq_playing() || seq_external() || eng_voices())
            busy_at = now;
        else if (now - busy_at >= 3000u) {
            busy_at = now;
            if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
                dirty_set = 0;
                touch_ui(1);
            }
        }
    }
    if (ui.redraw & 1u) {
        ui.redraw &= (uint8_t)~1u;
        draw_header();
    }
    if ((ui.redraw & 2u) && (now == last_view || now - last_view >= 33u || ui.save)) {
        last_view = now;
        ui.redraw &= (uint8_t)~2u;       /* (cleared first: input() between the bands may ask for another) */
        draw_view();
    }
    if (ui.redraw & 4u) {
        ui.redraw &= (uint8_t)~4u;
        draw_knobs();
    }
}

/* --------------------------------------------------------------- backup --- */
int app_backup_playing(void) { return seq_playing(); }
void app_backup_flush(void) { if (dirty_pat | dirty_set) save_all(); }
void app_backup_hold(int on) { (void)on; }
void app_backup_restored(void)
{
    settings_load();
    pat_load();
    prog_load(set.prog);
    settings_apply();
    dirty_pat = dirty_set = 0;
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "prog")) *got = set.prog;
    else if (!strcmp(what, "page")) *got = ui.page;
    else if (!strcmp(what, "voices")) *got = (int)eng_voices();
    else if (!strcmp(what, "playing")) *got = seq_playing();
    else if (!strcmp(what, "ext")) *got = seq_external();
    else if (!strcmp(what, "bpm")) *got = (int)(seq_bpm() + 0.5f);
    else if (!strcmp(what, "spk_off")) *got = spk_off;
    else if (!strcmp(what, "slot")) *got = eng_slot();
    else if (!strcmp(what, "octave")) *got = set.octave;
    else if (!strcmp(what, "wavesosc")) *got = eng_p[P_WAVE];
    else if (!strcmp(what, "decay1")) *got = eng_p[P_D1];
    else if (!strcmp(what, "semi1")) *got = eng_p[P_SEMI1];
    else if (!strcmp(what, "semi8")) *got = eng_p[P_SEMI8];
    else if (!strcmp(what, "pattern")) *got = pat_now;
    else if (!strcmp(what, "len")) *got = cur()->len;
    else if (!strncmp(what, "note", 4)) *got = cur()->s[atoi(what + 4) & 63].note[0];
    else if (!strncmp(what, "gate", 4)) *got = cur()->s[atoi(what + 4) & 63].len;
    else if (!strncmp(what, "wave", 4)) *got = cur()->s[atoi(what + 4) & 63].wave;
    else if (!strncmp(what, "cut", 3)) *got = cur()->s[atoi(what + 3) & 63].cut;
    else if (what[0] == 'p' && what[1] >= '0' && what[1] <= '9') *got = eng_p[atoi(what + 1) % NPARAM];
    else return 0;
    return 1;
}
#endif
