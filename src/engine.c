/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* engine.c - real-time generative mood music engine
 *
 * Everything is synthesized from scratch: no samples, no loops.
 * A small "composer" picks chords, bass lines, drum patterns and melodies
 * on the fly according to the selected mood (see moods.h), and a set of synth
 * voices (pads/strings, electric and acoustic piano, bells, plucks, synth lead,
 * horn, harp, music box, koto, nylon guitar, flutes, sitar, tanpura, 8-bit
 * square and triangle, bass and drums incl. tabla and timpani) play them
 * through a delay and a reverb. Background sounds (rain, thunder, wind,
 * ocean, fire, stream, birds, insects, vinyl, air, noise) are layered underneath.
 */
#include "engine.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <stdio.h>

#define PI_F     3.14159265358979f
#define TWO_PI_F 6.28318530717959f
#define MAXV     80
#define DELAY_MAX_SEC 2.0f



typedef struct { int n; int iv[7]; } Scale;
static const Scale SCALES[7] = {
    {7, {0, 2, 4, 5, 7, 9, 11}},  /* major            */
    {7, {0, 2, 3, 5, 7, 8, 10}},  /* minor            */
    {7, {0, 2, 3, 5, 7, 9, 10}},  /* dorian           */
    {5, {0, 2, 3, 7, 8}},         /* hirajoshi        */
    {7, {0, 2, 4, 6, 7, 9, 11}},  /* lydian (Yaman)   */
    {7, {0, 2, 4, 5, 7, 9, 10}},  /* mixolydian       */
    {5, {0, 2, 4, 7, 9}},         /* major pentatonic */
};

static const char *KEY_NAMES[12] = {"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};
static const char *CAT_NAMES[CATEGORY_COUNT] = {"Study", "Genres", "World", "Sounds only"};

/* ------------------------------------------------------------------ */
/* Mood definitions                                                    */
/* ------------------------------------------------------------------ */
typedef MoodDef Mood;

#define BUILTIN MOODS
#include "moods.h"

/* ---------------- custom moods (shared by every engine; edited from the UI thread) ---------------- */
static MoodDef *g_custom;          /* growable array */
static int *g_custom_id;
static int g_ncustom, g_custom_cap, g_next_custom = CUSTOM_BASE;
static volatile int g_def_lock;

/* The custom-mood list is changed only by the UI thread. The UI thread takes the lock while it changes the
 * list; the audio thread only ever *tries* the lock and, if it is busy, does that work one block later,
 * so the audio thread never waits on the UI. */
static void def_lock(void) { while (__atomic_test_and_set(&g_def_lock, __ATOMIC_ACQUIRE)) { } }
static int def_trylock(void) { return !__atomic_test_and_set(&g_def_lock, __ATOMIC_ACQUIRE); }
static void def_unlock(void) { __atomic_clear(&g_def_lock, __ATOMIC_RELEASE); }

/* Values shared between the UI and audio threads are read and written with these (single aligned words). */
static inline void st_i(int *p, int v) { __atomic_store_n(p, v, __ATOMIC_RELAXED); }
static inline int ld_i(const int *p) { return __atomic_load_n(p, __ATOMIC_RELAXED); }
static inline void st_f(float *p, float v) { __atomic_store(p, &v, __ATOMIC_RELAXED); }
static inline float ld_f(const float *p) { float v; __atomic_load(p, &v, __ATOMIC_RELAXED); return v; }

static int custom_index(int id)
{
    int i;
    for (i = 0; i < g_ncustom; i++) if (g_custom_id[i] == id) return i;
    return -1;
}
/* pointer to a definition; for custom moods only valid until the list changes */
static const MoodDef *def_of(int id)
{
    int i;
    if (id >= 0 && id < MOOD_COUNT) return &MOODS[id];
    i = custom_index(id);
    return i >= 0 ? &g_custom[i] : &MOODS[0];
}

static int mood_is_music(const Mood *m)
{
    return (m->pad + m->keys + m->arp + m->bass + m->drums + m->mel + m->drone) > 0.0f;
}
static float mood_tex_sum(const Mood *m)
{
    return m->rain + m->vinyl + m->air + m->stream + m->birds + m->fire + m->ocean + m->wind +
           m->thunder + m->insects + m->noise;
}

/* ------------------------------------------------------------------ */
/* DSP helpers                                                         */
/* ------------------------------------------------------------------ */
typedef struct { float ic1, ic2; } Svf;
typedef struct { float a1, a2, a3, k; } SvfC;

static SvfC svf_make(float fc, float sr, float k)
{
    SvfC c;
    float g;
    if (fc > sr * 0.45f) fc = sr * 0.45f;
    if (fc < 10.0f) fc = 10.0f;
    g = tanf(PI_F * fc / sr);
    c.k = k;
    c.a1 = 1.0f / (1.0f + g * (g + k));
    c.a2 = g * c.a1;
    c.a3 = g * c.a2;
    return c;
}

/* mode 0 = lowpass, 1 = bandpass, 2 = highpass */
static inline float svf_run(Svf *s, const SvfC *c, float v0, int mode)
{
    float v3 = v0 - s->ic2;
    float v1 = c->a1 * s->ic1 + c->a2 * v3;
    float v2 = s->ic2 + c->a2 * s->ic1 + c->a3 * v3;
    s->ic1 = 2.0f * v1 - s->ic1;
    s->ic2 = 2.0f * v2 - s->ic2;
    if (mode == 0) return v2;
    if (mode == 1) return v1;
    return v0 - c->k * v1 - v2;
}

static inline float polyblep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

static inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }
static inline float mtof(float m) { return 440.0f * powf(2.0f, (m - 69.0f) / 12.0f); }
static inline float saw_blep(float ph, float dt) { return 2.0f * ph - 1.0f - polyblep(ph, dt); }

static inline float pink_next(float *b, float w)
{
    float p;
    b[0] = 0.99886f * b[0] + w * 0.0555179f;
    b[1] = 0.99332f * b[1] + w * 0.0750759f;
    b[2] = 0.96900f * b[2] + w * 0.1538520f;
    b[3] = 0.86650f * b[3] + w * 0.3104856f;
    b[4] = 0.55000f * b[4] + w * 0.5329522f;
    b[5] = -0.7616f * b[5] - w * 0.0168980f;
    p = (b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362f) * 0.11f;
    b[6] = w * 0.115926f;
    return p;
}

/* ------------------------------------------------------------------ */
/* Voices                                                              */
/* ------------------------------------------------------------------ */
typedef struct {
    int active, inst, part;
    float freq, amp, gl, gr;
    int delay, gate, stage, age;
    float env, att_inc, dec_coef, sus, rel_coef;
    float ph[6];
    float pinc[6], penv[6], pcoef[6];   /* additive partials (piano, harp, music box) */
    float bright, bend;
    float lfo;
    float mod, mod_coef;
    float pitch_env, pe_coef;
    float cutoff;
    Svf f;
    SvfC fc;
} Voice;

typedef struct { float ph, f, fmul, amp, dec, pan; } Bubble;
typedef struct { int active, left, type, t, len, wait; float ph, base, amp, pan; } Bird;

/* ------------------------------------------------------------------ */
/* Engine                                                              */
/* ------------------------------------------------------------------ */
#define SCOPE_N 4096
#define NOTE_N 256
enum { RQ_MOOD, RQ_BLEND, RQ_NEXT, RQ_VIBE, RQ_REFRESH, RQ_CHIME };
#define RQ_N 64
typedef struct { int kind, mood, blend, blend2, key, bpm, prog; } Req;

struct Engine {
    int sr;
    unsigned rng;

    Voice v[MAXV];

    /* reverb (Freeverb style) */
    float *comb[2][8]; int comb_len[2][8], comb_pos[2][8]; float comb_store[2][8];
    float *ap[2][4];   int ap_len[2][4], ap_pos[2][4];
    float rev_fb, rev_damp;

    /* stereo ping-pong delay */
    float *dl[2]; int dl_len, dl_wpos; float dl_time, dl_target; Svf dl_lp[2]; SvfC dl_lpc;

    /* textures */
    float pink[7], pink2[7], pink3[7], pink4[7], pinkn[2][7];
    Svf rain_hp, rain_lp, drop[4], crack_hp, hiss_lp, air_lp;
    SvfC rain_hpc, rain_lpc, drop_c[4], crack_c, hiss_c, air_c;
    float drop_pan[4], brown, tex_lfo, tex_rev;
    Svf brook_hp, brook_lp, brook_lp2; SvfC brook_hpc, brook_lpc;
    Bubble bub[10];
    Bird bird[3];
    /* fire */
    float fire_brown; Svf fire_lp, crk_f[2]; SvfC fire_lpc, crk_c[2]; float crk_env[2], crk_pan[2], crk_dec[2];
    /* ocean */
    float wave_t[2], wave_len[2]; Svf ocean_lp[2]; SvfC ocean_lpc[2]; int tex_count;
    /* wind */
    float gust, gust_target; int gust_timer; Svf wind_bp[2]; SvfC wind_c[2];
    /* thunder */
    int th_active, th_t, th_len; float th_amp, th_mod, th_brown; int th_crack; Svf th_lp, th_bp; SvfC th_lpc, th_bpc;
    /* insects */
    float cic_ph, cic_mod, crk_ph; int crk_wait, crk_t; Svf cic_bp; SvfC cic_c;
    /* noise */
    float nz_brown[2]; Svf nz_lp[2]; SvfC nz_lpc;
    /* smoothed texture levels */
    float rain_s, vinyl_s, air_s, stream_s, birds_s, fire_s, ocean_s, wind_s, thunder_s, insects_s, noise_s;
    float amb_s, amb_target;

    /* master */
    Svf mlp[2]; SvfC mlpc; float mcut_s;
    float dc_x[2], dc_y[2];
    float wow_ph, wow_mul;
    float fade, vol_s, level, gain_s;

    /* Settings written by the UI (sh_*, atomic) and copied once per block into req_* for the audio code */
    int sh_playing, sh_parts, sh_lock, sh_songs;
    float sh_volume, sh_ambience, sh_energy, sh_tempo, sh_day_bright, sh_day_energy, sh_day_tempo;
    int req_playing, req_parts, req_lock, req_songs;
    float req_volume, req_ambience, req_energy, req_tempo;
    float req_day_bright, req_day_energy, req_day_tempo;
    /* single-producer (UI) / single-consumer (audio) request queue */
    Req rq[RQ_N];
    unsigned rq_w, rq_r;

    /* info for the UI, written by the audio thread (atomic) */
    int i_mood, i_blend, i_blend2, i_bpm, i_key, i_minor, i_base_bpm, i_prog, i_playing, i_music, i_amb;
    int i_song, i_gap;
    float i_spos, i_slen, i_level;

    /* state */
    int mood, blend, blend2, base, playing, silent;
    int pend_key, pend_bpm, pend_prog;     /* favorite to apply when playback starts */
    int parts, locked, songs;
    float energy, tempo_mul;
    Mood mix;
    const Mood *m;
    const Scale *scale;
    int spb;                                /* steps per bar */

    /* composer */
    double pos, next_step_at, step_len;
    int step, bar, bpm, key_root;
    int prog_idx, next_prog, chord_idx, bars_left;
    int chord_deg, tones[5], ntones, next_root;
    int intensity, drums_on, mel_on, arp_on, bass_on;
    int comp_pat, drum_var, cur_part;
    int mot_on[32], mot_deg[32], mot_rep, mel_rest;
    int arp_pat[8], arp_count;
    int last_sitar;
    /* songs */
    int song_num, sbar, song_bars, in_gap;

    /* timer chime (plays even while the music is paused) */
    float ch_freq[3], ch_env[3], ch_ph[3];
    int ch_delay[3], ch_on[3];

    /* what the visualizer sees */
    float scope[SCOPE_N * 2];
    int scope_w;
    NoteEvent notes[NOTE_N];
    unsigned note_seq;
};

static inline unsigned rng_u(Engine *e)
{
    unsigned x = e->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return e->rng = x;
}
static inline float rnd(Engine *e) { return (float)(rng_u(e) >> 8) * (1.0f / 16777216.0f); }
static inline int rndi(Engine *e, int n) { int r = (int)(rnd(e) * n); return r >= n ? n - 1 : r; }
static inline float noise(Engine *e) { return rnd(e) * 2.0f - 1.0f; }
static inline float clamp01(float x) { return x > 0 ? (x < 1 ? x : 1) : 0; }   /* NaN -> 0 */
static inline float clampf(float x, float lo, float hi) { return x > lo ? (x < hi ? x : hi) : lo; }

static float eff_energy(Engine *e) { return clamp01(e->energy + e->req_day_energy); }

static const float REV_SEND[I_COUNT] = {
    0.55f, 0.32f, 0.55f, 0.35f, 0.03f, 0.04f, 0.22f, 0.12f,
    0.35f, 0.30f, 0.38f, 0.25f, 0.45f, 0.10f, 0.02f,
    0.45f, 0.40f, 0.50f, 0.30f, 0.35f, 0.20f, 0.10f, 0.35f, 0.45f, 0.30f};

/* ------------------------------------------------------------------ */
static Voice *alloc_voice(Engine *e)
{
    int i, best = -1;
    float best_score = 1e9f;
    for (i = 0; i < MAXV; i++)
        if (!e->v[i].active) return &e->v[i];
    for (i = 0; i < MAXV; i++) {
        Voice *v = &e->v[i];
        float score = v->env * v->amp * (v->stage == 2 ? 0.3f : 1.0f) - v->age * 1e-9f;
        if (score < best_score) { best_score = score; best = i; }
    }
    return &e->v[best];
}

static void setup_partials(Voice *v, float sr, const float *ratio, const float *amp, const float *dec, int n)
{
    int k;
    for (k = 0; k < 6; k++) {
        if (k < n && ratio[k] > 0) {
            float fk = v->freq * ratio[k];
            v->pinc[k] = fk / sr;
            v->penv[k] = fk < sr * 0.45f ? amp[k] : 0.0f;
            v->pcoef[k] = expf(-1.0f / (dec[k] * sr));
        } else v->penv[k] = 0.0f;
    }
}

static void note_on(Engine *e, int inst, float midi, float vel, float dur, float pan, float delay)
{
    Voice *v;
    float sr = (float)e->sr, att = 0.002f, dtc = 1.0f, sus = 0.0f, rtc = 0.2f, amp = 0.1f;
    if (vel <= 0.0f) return;
    {   /* tell the visualizer */
        unsigned q = e->note_seq;   /* only this (audio) thread writes note_seq */
        NoteEvent *ev = &e->notes[q % NOTE_N];
        __atomic_store_n(&ev->seq, q + 1, __ATOMIC_RELAXED);
        st_i(&ev->midi, (int)midi); st_i(&ev->inst, inst); st_i(&ev->part, e->cur_part);
        st_f(&ev->vel, vel); st_f(&ev->delay, delay);
        __atomic_store_n(&e->note_seq, q + 1, __ATOMIC_RELEASE);
    }
    v = alloc_voice(e);
    memset(v, 0, sizeof(*v));
    v->active = 1;
    v->inst = inst;
    v->part = e->cur_part;
    v->freq = mtof(midi);
    if (pan < 0.0f) pan = 0.0f;
    if (pan > 1.0f) pan = 1.0f;
    v->gl = cosf(pan * PI_F * 0.5f);
    v->gr = sinf(pan * PI_F * 0.5f);
    if (delay < 0.0f) delay = 0.0f;
    v->delay = (int)(delay * sr);
    v->gate = (int)(dur * sr) + 1;

    switch (inst) {
    case I_PAD:
        att = 1.8f; sus = 1.0f; dtc = 1.0f; amp = 0.055f;
        rtc = dur * 0.35f;   /* shorter tails at fast tempos keep the voice count down */
        if (rtc > 1.2f) rtc = 1.2f;
        if (rtc < 0.3f) rtc = 0.3f;
        if (att > dur * 0.6f) att = dur * 0.6f;
        v->ph[0] = rnd(e); v->ph[1] = rnd(e); v->ph[2] = rnd(e);
        v->lfo = rnd(e);
        v->cutoff = e->m->pad_cut * (0.8f + 0.4f * rnd(e));
        v->fc = svf_make(v->cutoff, sr, 1.3f);
        break;
    case I_KEYS:
        att = 0.003f; dtc = 1.4f; rtc = 0.15f; amp = 0.13f;
        v->mod = 0.6f + 1.0f * vel;
        v->mod_coef = expf(-1.0f / (0.45f * sr));
        v->lfo = rnd(e);
        break;
    case I_BELL:
        att = 0.002f; dtc = 1.6f; rtc = 0.6f; amp = 0.07f;
        v->mod = 1.4f;
        v->mod_coef = expf(-1.0f / (0.5f * sr));
        break;
    case I_PLUCK:
        att = 0.002f; dtc = e->m->pluck_decay; rtc = 0.08f; amp = 0.11f;
        v->mod = 1.0f;
        v->mod_coef = expf(-1.0f / (0.12f * sr));
        v->ph[0] = rnd(e);
        break;
    case I_BASS:
        att = 0.008f; sus = 0.55f; dtc = 0.5f; rtc = 0.08f; amp = 0.26f;
        break;
    case I_KICK:
        att = 0.001f; dtc = 0.16f; rtc = 0.05f; amp = 0.42f;
        v->pitch_env = 1.0f;
        v->pe_coef = expf(-1.0f / (0.035f * sr));
        break;
    case I_SNARE:
        att = 0.001f; dtc = 0.075f; rtc = 0.05f; amp = 0.16f;
        v->pitch_env = 1.0f;
        v->pe_coef = expf(-1.0f / (0.03f * sr));
        v->fc = svf_make(2400.0f, sr, 1.4f);
        break;
    case I_HAT:
        att = 0.001f; dtc = dur > 0.1f ? 0.09f : 0.028f; rtc = 0.02f; amp = 0.06f;
        v->fc = svf_make(7500.0f, sr, 1.2f);
        v->gate = (int)(0.5f * sr);
        break;
    case I_LEAD: {
        float c = v->freq * 5.0f;
        att = 0.015f; sus = 0.7f; dtc = 0.5f; rtc = 0.2f; amp = 0.065f;
        v->ph[0] = rnd(e); v->ph[1] = rnd(e);
        v->fc = svf_make(c > 5500.0f ? 5500.0f : c, sr, 1.0f);
        break;
    }
    case I_PIANO: {
        int k;
        float d0 = 3.0f * sqrtf(261.6f / v->freq);
        if (d0 < 0.6f) d0 = 0.6f;
        if (d0 > 6.0f) d0 = 6.0f;
        att = 0.002f; dtc = d0 * 2.5f; rtc = 0.15f; amp = 0.11f;
        for (k = 0; k < 6; k++) {
            float kk = (float)(k + 1);
            float fk = v->freq * kk * sqrtf(1.0f + 0.0004f * kk * kk);
            v->pinc[k] = fk / sr;
            v->penv[k] = fk < sr * 0.45f ? powf(kk, -1.2f) * (k == 0 ? 1.0f : 0.35f + 0.65f * vel) : 0.0f;
            v->pcoef[k] = expf(-1.0f / ((d0 / (1.0f + 0.7f * k)) * sr));
        }
        break;
    }
    case I_HARP: {
        static const float R[6] = {1, 2, 3, 4, 5, 6};
        float A[6], D[6], d0 = 2.2f * sqrtf(261.6f / v->freq);
        int k;
        if (d0 < 0.8f) d0 = 0.8f;
        if (d0 > 4.0f) d0 = 4.0f;
        for (k = 0; k < 6; k++) {
            A[k] = powf((float)(k + 1), -1.8f) * (k == 0 ? 1.0f : 0.5f + 0.5f * vel);
            D[k] = d0 / (1.0f + 0.5f * k);
        }
        setup_partials(v, sr, R, A, D, 6);
        att = 0.001f; dtc = d0 * 2.5f; rtc = 0.5f; amp = 0.12f;
        break;
    }
    case I_MUSICBOX: {
        static const float R[5] = {1.0f, 2.0f, 3.01f, 5.4f, 8.9f};
        static const float A[5] = {1.0f, 0.25f, 0.12f, 0.18f, 0.06f};
        static const float D[5] = {1.6f, 0.9f, 0.5f, 0.25f, 0.12f};
        setup_partials(v, sr, R, A, D, 5);
        att = 0.0005f; dtc = 3.0f; rtc = 0.4f; amp = 0.07f;
        break;
    }
    case I_KOTO:
        att = 0.001f; dtc = 1.4f; rtc = 0.3f; amp = 0.11f;
        v->mod = 1.0f; v->mod_coef = expf(-1.0f / (0.08f * sr));
        v->bright = 12.0f; v->bend = 0.015f;
        v->pitch_env = 1.0f; v->pe_coef = expf(-1.0f / (0.06f * sr));
        v->ph[0] = rnd(e);
        break;
    case I_GUITAR:
        att = 0.002f; dtc = 1.1f; rtc = 0.15f; amp = 0.10f;
        v->mod = 1.0f; v->mod_coef = expf(-1.0f / (0.12f * sr));
        v->bright = 5.0f; v->bend = 0.0f;
        v->ph[0] = rnd(e);
        break;
    case I_FLUTE:
    case I_DIZI:
        att = 0.08f; sus = 0.8f; dtc = 0.6f; rtc = 0.25f; amp = inst == I_DIZI ? 0.075f : 0.085f;
        v->pitch_env = 1.0f; v->pe_coef = expf(-1.0f / (0.07f * sr));
        v->fc = svf_make(v->freq, sr, 0.25f);
        break;
    case I_SQUARE:
        att = 0.002f; sus = 0.55f; dtc = 0.2f; rtc = 0.04f; amp = 0.045f;
        break;
    case I_CHIPBASS:
        att = 0.002f; sus = 0.9f; dtc = 1.0f; rtc = 0.03f; amp = 0.22f;
        break;
    case I_HORN:
        att = 0.09f; sus = 0.85f; dtc = 0.8f; rtc = 0.3f; amp = 0.075f;
        v->ph[0] = rnd(e); v->lfo = rnd(e);
        v->fc = svf_make(v->freq * 1.5f, sr, 1.1f);
        break;
    case I_SITAR:
        att = 0.002f; dtc = 1.3f; rtc = 0.2f; amp = 0.085f;
        v->mod = 1.0f; v->mod_coef = expf(-1.0f / (0.15f * sr));
        v->ph[0] = rnd(e); v->ph[1] = rnd(e);
        if (e->last_sitar > 0 && abs((int)midi - e->last_sitar) <= 4 && rnd(e) < 0.5f) {
            v->bend = mtof((float)e->last_sitar) / v->freq - 1.0f;   /* meend: glide from previous note */
            v->pitch_env = 1.0f;
            v->pe_coef = expf(-1.0f / (0.07f * sr));
        }
        e->last_sitar = (int)midi;
        break;
    case I_TANPURA:
        att = 0.01f; dtc = 3.5f; rtc = 1.0f; amp = 0.06f;
        v->mod = 1.0f; v->mod_coef = expf(-1.0f / (1.2f * sr));
        v->ph[0] = rnd(e);
        break;
    case I_TABLA_HI:
        att = 0.0005f; dtc = dur > 0.1f ? 0.35f : 0.13f; rtc = 0.05f; amp = 0.12f;
        v->gate = (int)(1.0f * sr);
        v->fc = svf_make(v->freq * 3.0f, sr, 0.8f);
        break;
    case I_TABLA_LO:
        att = 0.0005f; dtc = 0.35f; rtc = 0.08f; amp = 0.3f;
        v->pitch_env = 1.0f; v->pe_coef = expf(-1.0f / (0.12f * sr));
        v->gate = (int)(1.0f * sr);
        break;
    case I_CRASH:
        att = 0.001f; dtc = 1.1f; rtc = 0.3f; amp = 0.07f;
        v->fc = svf_make(4500.0f, sr, 0.9f);
        v->gate = (int)(2.5f * sr);
        break;
    case I_TIMPANI:
        att = 0.001f; dtc = 1.0f; rtc = 0.3f; amp = 0.35f;
        v->pitch_env = 1.0f; v->pe_coef = expf(-1.0f / (0.2f * sr));
        v->gate = (int)(2.0f * sr);
        break;
    }
    v->amp = amp * vel;
    v->sus = sus;
    v->att_inc = 1.0f / (att * sr);
    v->dec_coef = expf(-1.0f / (dtc * sr));
    v->rel_coef = expf(-1.0f / (rtc * sr));
}

static inline float voice_tick(Engine *e, Voice *v)
{
    float sr = (float)e->sr, out = 0.0f, f, dt;

    if (v->delay > 0) { v->delay--; return 0.0f; }
    v->age++;

    if (v->gate > 0 && --v->gate == 0 && v->stage < 2) v->stage = 2;
    switch (v->stage) {
    case 0:
        v->env += v->att_inc;
        if (v->env >= 1.0f) { v->env = 1.0f; v->stage = 1; }
        break;
    case 1:
        v->env = v->sus + (v->env - v->sus) * v->dec_coef;
        if (v->sus <= 0.0f && v->env < 1e-4f) { v->active = 0; return 0.0f; }
        break;
    default:
        v->env *= v->rel_coef;
        if (v->env < 3e-4f) { v->active = 0; return 0.0f; }
        break;
    }

    switch (v->inst) {
    case I_PAD: {
        static const float det[3] = {1.0f, 1.0041f, 0.9959f};
        int k;
        float s = 0.0f;
        f = v->freq * e->wow_mul;
        for (k = 0; k < 3; k++) {
            dt = f * det[k] / sr;
            v->ph[k] = wrap1(v->ph[k] + dt);
            s += saw_blep(v->ph[k], dt);
        }
        if ((v->age & 31) == 0) {
            v->lfo = wrap1(v->lfo + 32.0f * 0.07f / sr);
            v->fc = svf_make(v->cutoff * (1.0f + 0.3f * sinf(TWO_PI_F * v->lfo)), sr, 1.3f);
        }
        out = svf_run(&v->f, &v->fc, s * 0.33f, 0);
        break;
    }
    case I_KEYS: {
        float m;
        f = v->freq * e->wow_mul;
        v->ph[0] = wrap1(v->ph[0] + f / sr);
        v->mod *= v->mod_coef;
        m = sinf(TWO_PI_F * v->ph[0]) * (v->mod + 0.12f);
        out = sinf(TWO_PI_F * v->ph[0] + m);
        v->lfo = wrap1(v->lfo + 4.2f / sr);
        out *= 1.0f - 0.10f * (0.5f + 0.5f * sinf(TWO_PI_F * v->lfo));
        break;
    }
    case I_BELL: {
        float m;
        f = v->freq * e->wow_mul;
        v->ph[0] = wrap1(v->ph[0] + f / sr);
        v->ph[1] = wrap1(v->ph[1] + 3.0f * f / sr);
        v->ph[2] = wrap1(v->ph[2] + 2.0f * f / sr);
        v->mod *= v->mod_coef;
        m = sinf(TWO_PI_F * v->ph[1]) * v->mod;
        out = sinf(TWO_PI_F * v->ph[0] + m) + 0.18f * sinf(TWO_PI_F * v->ph[2]);
        break;
    }
    case I_PLUCK: {
        dt = v->freq / sr;
        v->ph[0] = wrap1(v->ph[0] + dt);
        v->mod *= v->mod_coef;
        if ((v->age & 7) == 1)
            v->fc = svf_make(v->freq * (1.2f + 10.0f * v->mod), sr, 1.0f);
        out = svf_run(&v->f, &v->fc, saw_blep(v->ph[0], dt), 0);
        break;
    }
    case I_BASS: {
        float s;
        v->ph[0] = wrap1(v->ph[0] + v->freq / sr);
        s = sinf(TWO_PI_F * v->ph[0]) + 0.22f * sinf(2.0f * TWO_PI_F * v->ph[0]);
        out = tanhf(1.4f * s) * 0.8f;
        break;
    }
    case I_KICK:
        v->pitch_env *= v->pe_coef;
        f = 46.0f + 75.0f * v->pitch_env;
        v->ph[0] = wrap1(v->ph[0] + f / sr);
        out = sinf(TWO_PI_F * v->ph[0]);
        break;
    case I_SNARE:
        v->pitch_env *= v->pe_coef;
        v->ph[0] = wrap1(v->ph[0] + 185.0f / sr);
        out = svf_run(&v->f, &v->fc, noise(e), 1) * 1.3f + 0.35f * v->pitch_env * sinf(TWO_PI_F * v->ph[0]);
        break;
    case I_HAT:
        out = svf_run(&v->f, &v->fc, noise(e), 2);
        break;
    case I_LEAD: {
        float vib, s, ramp = v->age / (0.3f * sr);
        if (ramp > 1.0f) ramp = 1.0f;
        v->lfo = wrap1(v->lfo + 5.5f / sr);
        vib = 1.0f + 0.004f * ramp * sinf(TWO_PI_F * v->lfo);
        f = v->freq * e->wow_mul * vib;
        dt = f / sr;
        v->ph[0] = wrap1(v->ph[0] + dt);
        v->ph[1] = wrap1(v->ph[1] + dt * 1.006f);
        s = saw_blep(v->ph[0], dt) + saw_blep(v->ph[1], dt * 1.006f);
        out = svf_run(&v->f, &v->fc, s * 0.5f, 0);
        break;
    }
    case I_PIANO:
    case I_HARP:
    case I_MUSICBOX: {
        int k;
        for (k = 0; k < 6; k++) {
            if (v->penv[k] < 1e-5f) continue;
            v->ph[k] = wrap1(v->ph[k] + v->pinc[k]);
            out += sinf(TWO_PI_F * v->ph[k]) * v->penv[k];
            v->penv[k] *= v->pcoef[k];
        }
        if (v->inst == I_PIANO && v->age < (int)(0.004f * sr)) out += noise(e) * 0.08f * (1.0f - v->age / (0.004f * sr));
        if (v->inst == I_HARP && v->age < (int)(0.002f * sr)) out += noise(e) * 0.05f;
        out *= 0.8f;
        break;
    }
    case I_KOTO:
    case I_GUITAR: {
        v->pitch_env *= v->pe_coef;
        f = v->freq * (1.0f + v->bend * v->pitch_env);
        dt = f / sr;
        v->ph[0] = wrap1(v->ph[0] + dt);
        v->mod *= v->mod_coef;
        if ((v->age & 7) == 1) v->fc = svf_make(v->freq * (1.0f + v->bright * v->mod), sr, 1.2f);
        out = svf_run(&v->f, &v->fc, saw_blep(v->ph[0], dt), 0);
        break;
    }
    case I_FLUTE:
    case I_DIZI: {
        float vib, ramp = (v->age - 0.25f * sr) / (0.4f * sr), tone, br;
        if (ramp < 0.0f) ramp = 0.0f;
        if (ramp > 1.0f) ramp = 1.0f;
        v->pitch_env *= v->pe_coef;
        v->lfo = wrap1(v->lfo + 5.0f / sr);
        vib = 1.0f + 0.006f * ramp * sinf(TWO_PI_F * v->lfo);
        f = v->freq * (1.0f - 0.03f * v->pitch_env) * vib;
        v->ph[0] = wrap1(v->ph[0] + f / sr);
        tone = sinf(TWO_PI_F * v->ph[0]) + 0.12f * sinf(2.0f * TWO_PI_F * v->ph[0]) + 0.05f * sinf(3.0f * TWO_PI_F * v->ph[0]);
        if (v->inst == I_DIZI) tone += 0.3f * tanhf(6.0f * tone) - 0.1f * tone;   /* membrane buzz */
        br = svf_run(&v->f, &v->fc, noise(e), 1);
        out = tone * 0.8f + br * 0.9f + noise(e) * 0.06f * v->pitch_env;
        break;
    }
    case I_SQUARE: {
        float p2;
        dt = v->freq / sr;
        v->ph[0] = wrap1(v->ph[0] + dt);
        p2 = wrap1(v->ph[0] + 0.75f);
        out = (v->ph[0] < 0.25f ? 1.0f : -1.0f) + polyblep(v->ph[0], dt) - polyblep(p2, dt);
        out *= 0.6f;
        break;
    }
    case I_CHIPBASS:
        v->ph[0] = wrap1(v->ph[0] + v->freq / sr);
        out = 4.0f * fabsf(v->ph[0] - 0.5f) - 1.0f;
        break;
    case I_HORN: {
        float ramp = v->age / (0.4f * sr), c;
        if (ramp > 1.0f) ramp = 1.0f;
        v->lfo = wrap1(v->lfo + 5.0f / sr);
        f = v->freq * (1.0f + 0.003f * ramp * sinf(TWO_PI_F * v->lfo));
        dt = f / sr;
        v->ph[0] = wrap1(v->ph[0] + dt);
        if ((v->age & 15) == 1) {
            c = v->freq * (1.5f + 3.5f * v->env);
            v->fc = svf_make(c > 4000.0f ? 4000.0f : c, sr, 1.1f);
        }
        out = svf_run(&v->f, &v->fc, saw_blep(v->ph[0], dt), 0) * 0.9f;
        break;
    }
    case I_SITAR: {
        float s;
        v->pitch_env *= v->pe_coef;
        f = v->freq * (1.0f + v->bend * v->pitch_env);
        dt = f / sr;
        v->ph[0] = wrap1(v->ph[0] + dt);
        v->mod *= v->mod_coef;
        if ((v->age & 7) == 1) v->fc = svf_make(v->freq * (2.0f + 10.0f * v->mod), sr, 0.35f);
        s = saw_blep(v->ph[0], dt);
        out = tanhf(1.5f * svf_run(&v->f, &v->fc, s, 0)) * 0.7f;
        break;
    }
    case I_TANPURA:
        dt = v->freq / sr;
        v->ph[0] = wrap1(v->ph[0] + dt);
        v->mod *= v->mod_coef;
        if ((v->age & 15) == 1) v->fc = svf_make(v->freq * (1.5f + 9.0f * (1.0f - v->mod)), sr, 0.3f);
        out = svf_run(&v->f, &v->fc, saw_blep(v->ph[0], dt), 0) * 0.7f;
        break;
    case I_TABLA_HI:
        v->ph[0] = wrap1(v->ph[0] + v->freq / sr);
        v->ph[1] = wrap1(v->ph[1] + 2.0f * v->freq / sr);
        v->ph[2] = wrap1(v->ph[2] + 3.0f * v->freq / sr);
        out = sinf(TWO_PI_F * v->ph[0]) + 0.5f * sinf(TWO_PI_F * v->ph[1]) + 0.25f * sinf(TWO_PI_F * v->ph[2]);
        if (v->age < (int)(0.004f * sr)) out += svf_run(&v->f, &v->fc, noise(e), 1) * 2.0f;
        break;
    case I_TABLA_LO:
        v->pitch_env *= v->pe_coef;
        f = 78.0f * (1.0f + 0.4f * (1.0f - v->pitch_env));
        v->ph[0] = wrap1(v->ph[0] + f / sr);
        out = sinf(TWO_PI_F * v->ph[0]);
        break;
    case I_CRASH:
        out = svf_run(&v->f, &v->fc, noise(e), 2) * (1.0f + 0.25f * sinf(TWO_PI_F * 7.0f * v->age / sr));
        break;
    case I_TIMPANI:
        v->pitch_env *= v->pe_coef;
        f = v->freq * (1.0f + 0.02f * v->pitch_env);
        v->ph[0] = wrap1(v->ph[0] + f / sr);
        v->ph[1] = wrap1(v->ph[1] + 1.5f * f / sr);
        v->ph[2] = wrap1(v->ph[2] + 1.99f * f / sr);
        out = sinf(TWO_PI_F * v->ph[0]) + 0.5f * sinf(TWO_PI_F * v->ph[1]) + 0.25f * sinf(TWO_PI_F * v->ph[2]);
        if (v->age < (int)(0.01f * sr)) out += noise(e) * 0.4f;
        out *= 0.6f;
        break;
    }
    return out * v->env * v->amp;
}

/* ------------------------------------------------------------------ */
/* Music theory helpers                                                */
/* ------------------------------------------------------------------ */
#define KEYS_INST(m) ((m)->keys_inst ? (m)->keys_inst : I_KEYS)
#define ARP_INST(m)  ((m)->arp_inst ? (m)->arp_inst : I_PLUCK)
#define BASS_INST(m) ((m)->bass_inst ? (m)->bass_inst : I_BASS)

static int deg_to_midi(Engine *e, int deg)
{
    int n = e->scale->n;
    int o = deg >= 0 ? deg / n : -((-deg + n - 1) / n);
    int d = deg - o * n;
    return e->key_root + o * 12 + e->scale->iv[d];
}

/* place a note (by pitch class) into [lo, lo+12) */
static int place(int note, int lo) { return lo + (((note - lo) % 12) + 12) % 12; }

static float beat_sec(Engine *e) { return (float)(e->step_len * 4.0 / e->sr); }
static float step_sec(Engine *e) { return (float)(e->step_len / e->sr); }
static float bar_sec(Engine *e) { return (float)(e->step_len * e->spb / e->sr); }

static float tdelay(Engine *e, int s)
{
    float d = 0.0f;
    if (e->m->swing8) { if ((s & 3) == 2) d = e->m->swing * 2.0f * step_sec(e); }
    else if (s & 1) d = e->m->swing * step_sec(e);
    return d + rnd(e) * 0.006f;
}

static int is_chord_degree(Engine *e, int deg)
{
    int n = e->scale->n;
    int r = (((deg - e->chord_deg) % n) + n) % n;
    return r == 0 || r == 2 || r == 4;
}

/* ------------------------------------------------------------------ */
/* Composer                                                            */
/* ------------------------------------------------------------------ */
static void gen_motif(Engine *e)
{
    static const float W16[16] = {1.0f,.12f,.4f,.15f,.75f,.12f,.4f,.2f,.9f,.12f,.4f,.15f,.75f,.12f,.45f,.25f};
    static const float W12[12] = {1.0f,.12f,.4f,.15f,.7f,.12f,.4f,.15f,.7f,.12f,.4f,.2f};
    int n = e->scale->n, lo = (2 * n) / 7, hi = (11 * n) / 7, len = 2 * e->spb;
    int i, deg = lo + 2 + rndi(e, n / 2 + 1), count = 0;
    float dens = e->m->mel_density * (0.5f + eff_energy(e));
    for (i = 0; i < len; i++) {
        float w = e->spb == 12 ? W12[i % 12] : W16[i & 15];
        e->mot_on[i] = rnd(e) < w * dens * 1.6f;
        if (e->mot_on[i]) {
            float r = rnd(e);
            int st = r < .15f ? -2 : r < .45f ? -1 : r < .75f ? 1 : r < .9f ? 2 : r < .95f ? 0 : (rnd(e) < .5f ? 3 : -3);
            deg += st;
            if (deg > hi) deg = 2 * hi - deg;
            if (deg < lo) deg = 2 * lo - deg;
            count++;
        }
        e->mot_deg[i] = deg;
    }
    if (count < 3) { e->mot_on[0] = 1; e->mot_on[8] = 1; e->mot_on[e->spb + 4] = 1; }
}

static void mutate_motif(Engine *e)
{
    int k;
    for (k = 0; k < 2; k++) {
        int i = rndi(e, 2 * e->spb);
        if (e->mot_on[i]) e->mot_deg[i] += rnd(e) < .5f ? 1 : -1;
        else if ((i & 1) == 0 && rnd(e) < .5f) e->mot_on[i] = 1;
    }
}

static void gen_arp(Engine *e)
{
    static const int P[5][8] = {
        {0,1,2,3,4,3,2,1}, {0,2,1,3,2,4,3,5}, {0,1,2,4,2,1,3,2}, {0,2,4,2,1,3,5,3}, {0,3,1,4,2,5,3,6}};
    memcpy(e->arp_pat, P[rndi(e, 5)], sizeof(e->arp_pat));
}

static void update_layers(Engine *e)
{
    const Mood *m = e->m;
    float en = eff_energy(e);
    e->drums_on = m->drums > 0 && e->intensity >= 1 && en >= 0.15f;
    e->bass_on  = m->bass > 0 && (e->bar >= 4 || m->drums <= 0 || m->bass_style == 0);
    if (m->drums <= 0) e->mel_on = e->intensity >= 1;
    else e->mel_on = e->intensity >= 2 || (e->intensity == 1 && rnd(e) < 0.35f);
    if (m->mel <= 0) e->mel_on = 0;
    e->arp_on = m->arp > 0;
    if (e->songs && e->sbar >= e->song_bars - 2) { e->drums_on = 0; e->mel_on = 0; }
}

static void new_section(Engine *e)
{
    float r = rnd(e), en = eff_energy(e);

    if (e->bar == 0) e->intensity = 0;
    else if (e->bar == 4) e->intensity = 1;
    else if (e->intensity == 0) e->intensity = r < .7f ? 1 : 2;
    else if (e->intensity == 1) e->intensity = r < .5f ? 2 : r < .85f ? 1 : 0;
    else e->intensity = r < .4f ? 1 : r < .9f ? 2 : 0;

    /* energy slider bends the arrangement */
    if (en < 0.35f && e->intensity == 2) e->intensity = 1;
    if (en > 0.65f && e->intensity == 0 && e->bar >= 4) e->intensity = 1;
    if (en > 0.8f && e->bar >= 4 && rnd(e) < 0.6f) e->intensity = 2;

    /* anime-style lift: up a whole step for the "final chorus" */
    if (e->m->modulate && !e->locked && e->bar > 0 && e->bar % 32 == 0) {
        e->key_root += 2;
        if (e->key_root > 57) e->key_root -= 12;
    }
    /* occasional key change for long sessions (not when the vibe is locked) */
    else if (!e->locked && !e->songs && e->bar > 0 && e->bar % 32 == 0 && rnd(e) < 0.4f) {
        e->key_root += rnd(e) < 0.5f ? 5 : -5;
        if (e->key_root > 56) e->key_root -= 12;
        if (e->key_root < 45) e->key_root += 12;
    }

    update_layers(e);
    e->drum_var = rndi(e, 4);
    gen_motif(e);
    e->mot_rep = 0;
    gen_arp(e);
}

static void build_tones(Engine *e, int deg)
{
    const Mood *m = e->m;
    int i;
    e->chord_deg = deg;
    for (i = 0; i < 5; i++) e->tones[i] = deg_to_midi(e, deg + 2 * i);
    e->ntones = 4;
    if (m->ninth > 0 && ((e->tones[4] - e->tones[0]) % 12) == 2) e->ntones = 5;
    if (m->ninth < 0) e->tones[3] = e->tones[0] + 12;   /* plain triads */
}

static void next_chord(Engine *e)
{
    const Mood *m = e->m;
    int i, deg, peek;
    float dur = bar_sec(e) * m->bars_per_chord;

    e->chord_idx = (e->chord_idx + 1) & 3;
    if (e->chord_idx == 0) e->prog_idx = e->next_prog;
    if (e->chord_idx == 3) e->next_prog = (!e->locked && rnd(e) < 0.4f) ? rndi(e, 4) : e->prog_idx;

    deg = m->prog[e->prog_idx][e->chord_idx];
    peek = e->chord_idx == 3 ? m->prog[e->next_prog][0] : m->prog[e->prog_idx][e->chord_idx + 1];
    build_tones(e, deg);
    e->next_root = deg_to_midi(e, peek);

    if (e->parts & PART_CHORDS) {
        e->cur_part = PART_CHORDS;
        if (m->pad > 0) {
            float lv = m->pad * (e->intensity == 0 ? 1.0f : 0.85f);
            note_on(e, I_PAD, (float)place(e->tones[0], 40), lv * 0.8f, dur + 0.05f, 0.5f, 0.0f);
            for (i = 1; i < 4; i++)
                note_on(e, I_PAD, (float)place(e->tones[i], 55), lv, dur + 0.05f, 0.2f + 0.3f * i, 0.0f);
        }
        if (m->keys_style == 3 && m->keys > 0) {
            int n = e->ntones;
            for (i = 1; i < n; i++)
                note_on(e, KEYS_INST(m), (float)place(e->tones[i], 57), m->keys * (0.45f + 0.15f * rnd(e)),
                        dur * 0.9f, 0.3f + 0.1f * i, (i - 1) * (0.06f + 0.05f * rnd(e)));
        }
    }
    if (m->bass_style == 0 && e->bass_on && (e->parts & PART_BASS)) {
        e->cur_part = PART_BASS;
        note_on(e, BASS_INST(m), (float)place(e->tones[0], 36), m->bass * 0.7f, dur * 0.95f, 0.5f, 0.0f);
    }
}

static void play_chord_keys(Engine *e, float vel, float dur, float delay)
{
    int i;
    for (i = 1; i < e->ntones; i++)
        note_on(e, KEYS_INST(e->m), (float)place(e->tones[i], 55), vel * (0.9f + 0.2f * rnd(e)), dur,
                0.35f + 0.08f * i, delay + (i - 1) * (e->m->keys_inst == I_GUITAR ? 0.022f : 0.012f));
    if (e->ntones < 5)
        note_on(e, KEYS_INST(e->m), (float)place(e->tones[0], 55), vel * 0.8f, dur, 0.4f, delay);
}

static void do_keys(Engine *e, int s)
{
    static const signed char P1[4][6] = {{0,-1},{0,10,-1},{0,14,-1},{2,10,-1}};
    static const signed char P2[6][6] = {{0,6,-1},{2,10,-1},{0,10,14,-1},{4,12,-1},{6,14,-1},{0,8,-1}};
    static const signed char P4[2][6] = {{0,3,6,10,13,-1},{0,3,6,8,11,14}};
    static const signed char P5[3][6] = {{2,10,-1},{3,6,10,14,-1},{2,6,10,14,-1}};
    const Mood *m = e->m;
    const signed char *p;
    int k, hit = 0, next = 16, st = m->keys_style;
    if (m->keys <= 0 || st == 0 || st == 3 || e->spb != 16 || !(e->parts & PART_CHORDS)) return;
    if (s == 0) e->comp_pat = st == 1 ? rndi(e, 4) : st == 2 ? rndi(e, 6) : st == 4 ? rndi(e, 2) : rndi(e, 3);
    /* the style can change mid-bar (new mood, blend, live edit): keep the index inside the current table */
    {
        int rows = st == 1 ? 4 : st == 2 ? 6 : st == 4 ? 2 : 3;
        if (e->comp_pat < 0 || e->comp_pat >= rows) e->comp_pat = 0;
    }
    p = st == 1 ? P1[e->comp_pat] : st == 2 ? P2[e->comp_pat] : st == 4 ? P4[e->comp_pat] : P5[e->comp_pat];
    for (k = 0; k < 6 && p[k] >= 0; k++) {
        if (p[k] == s) {
            hit = 1;
            if (k < 5 && p[k + 1] > s) next = p[k + 1];
        }
    }
    if (!hit) return;
    e->cur_part = PART_CHORDS;
    {
        float d = (next - s) * step_sec(e);
        if (st == 2) d *= rnd(e) < .5f ? 0.45f : 0.85f;
        else if (st == 5) d = beat_sec(e) * 0.3f;
        else d *= 0.95f;
        play_chord_keys(e, m->keys * (0.5f + 0.15f * rnd(e)), d, tdelay(e, s));
    }
}

static void do_bass(Engine *e, int s)
{
    const Mood *m = e->m;
    float b = beat_sec(e), lv = m->bass, st = step_sec(e);
    int root = place(e->tones[0], 36), bi = BASS_INST(m);
    if (!e->bass_on || m->bass <= 0 || !(e->parts & PART_BASS) || e->spb != 16) return;
    e->cur_part = PART_BASS;
    switch (m->bass_style) {
    case 1:
        if (s == 0) note_on(e, bi, (float)root, lv, b * 1.6f, 0.5f, tdelay(e, s));
        else if (s == 10 && rnd(e) < .7f)
            note_on(e, bi, (float)(rnd(e) < .5f ? root : root + (e->tones[2] - e->tones[0])), lv * .8f, b * .45f, .5f, tdelay(e, s));
        else if (s == 14 && rnd(e) < .3f) note_on(e, bi, (float)(root + 12), lv * .6f, b * .2f, .5f, tdelay(e, s));
        break;
    case 2: /* walking */
        if ((s & 3) == 0) {
            int beat = s >> 2, n;
            if (beat == 0) n = root;
            else if (beat == 3 && e->bars_left == 0) n = place(e->next_root, 36) + (rnd(e) < .5f ? 1 : -1);
            else {
                int t = 1 + rndi(e, 3);
                n = root + (e->tones[t] - e->tones[0]);
                if (rnd(e) < .3f) n = deg_to_midi(e, e->chord_deg + 1) - e->tones[0] + root;
            }
            note_on(e, bi, (float)n, lv * (beat == 0 ? 1.0f : .8f), b * .9f, .5f, rnd(e) * .005f);
        }
        break;
    case 3: /* driving 8ths */
        if ((s & 1) == 0) {
            int n = root;
            if ((s == 6 || s == 14) && rnd(e) < .3f) n += 12;
            note_on(e, bi, (float)n, lv * ((s & 3) == 0 ? 0.9f : 0.65f), b * .38f, .5f, 0.0f);
        }
        break;
    case 4: /* syncopated */
        if (s == 0) note_on(e, bi, (float)root, lv, b * 1.5f, .5f, 0.0f);
        else if (s == 6 && rnd(e) < .6f) note_on(e, bi, (float)root, lv * .7f, b * .4f, .5f, 0.0f);
        else if (s == 10) note_on(e, bi, (float)root, lv * .85f, b * 1.0f, .5f, 0.0f);
        else if (s == 14 && rnd(e) < .3f) note_on(e, bi, (float)(root + 7), lv * .6f, b * .3f, .5f, 0.0f);
        break;
    case 5: { /* city pop funk */
        int fifth = root + (e->tones[2] - e->tones[0]), sev = root + (e->tones[3] - e->tones[0]);
        if (s == 0) note_on(e, bi, (float)root, lv, st * 1.6f, .5f, tdelay(e, s));
        else if (s == 3) note_on(e, bi, (float)(root + 12), lv * .7f, st * .6f, .5f, tdelay(e, s));
        else if (s == 6) note_on(e, bi, (float)root, lv * .85f, st * 1.2f, .5f, tdelay(e, s));
        else if (s == 8 && rnd(e) < .6f) note_on(e, bi, (float)fifth, lv * .7f, st * 1.0f, .5f, tdelay(e, s));
        else if (s == 10) note_on(e, bi, (float)root, lv * .85f, st * .8f, .5f, tdelay(e, s));
        else if (s == 11) note_on(e, bi, (float)(root + 12), lv * .65f, st * .6f, .5f, tdelay(e, s));
        else if (s == 14 && rnd(e) < .6f) note_on(e, bi, (float)sev, lv * .7f, st * 1.2f, .5f, tdelay(e, s));
        break;
    }
    case 6: { /* bossa nova */
        int fifth = root + (e->tones[2] - e->tones[0]);
        if (fifth - root > 7) fifth -= 12;
        if (s == 0 || s == 8) note_on(e, bi, (float)root, lv, st * 2.8f, .5f, 0.0f);
        else if (s == 3 || s == 11) note_on(e, bi, (float)fifth, lv * .7f, st * .9f, .5f, 0.0f);
        else if (s == 4 || s == 12) note_on(e, bi, (float)fifth, lv * .85f, st * 3.6f, .5f, 0.0f);
        break;
    }
    case 8: /* anime / pop-rock: driving octave 8ths */
        if ((s & 1) == 0) note_on(e, bi, (float)(root + ((s & 2) ? 12 : 0)), lv * ((s & 3) == 0 ? .9f : .7f), b * .35f, .5f, 0.0f);
        break;
    case 7: /* house: off-beat bass */
        if ((s & 3) == 2) note_on(e, bi, (float)(s == 14 && rnd(e) < .3f ? root + 12 : root), lv * .85f, b * .35f, .5f, 0.0f);
        else if (s == 15 && rnd(e) < .2f) note_on(e, bi, (float)(root + (e->tones[2] - e->tones[0])), lv * .5f, st * .8f, .5f, 0.0f);
        break;
    }
}

static void hit(Engine *e, int inst, float vel, int s, float pan)
{
    float base = 60.0f, dur = 1.0f, en = eff_energy(e);
    if (inst == I_KICK) base = 40.0f;
    else if (inst == I_TIMPANI) base = (float)place(e->key_root, 38);
    else if (inst == I_TABLA_HI) base = (float)place(e->key_root, 62);
    if (inst == I_TABLA_HI && vel < 0) { vel = -vel; dur = 0.3f; }   /* negative = ringing stroke */
    else if (inst == I_TABLA_HI) dur = 0.05f;
    note_on(e, inst, base, vel * e->m->drums * (0.55f + 0.9f * en) * (0.85f + 0.3f * rnd(e)), dur, pan, tdelay(e, s));
}

static void do_drums(Engine *e, int s)
{
    const Mood *m = e->m;
    int fillbar = (e->bar % 8) == 7;
    if (!e->drums_on || !(e->parts & PART_DRUMS)) return;
    if ((e->spb == 12) != (m->drum_style == 9)) return;
    e->cur_part = PART_DRUMS;
    switch (m->drum_style) {
    case 1: /* lo-fi boom bap */
        if (s == 0 || s == 10 || (s == 7 && e->drum_var == 1) || (s == 3 && e->drum_var == 2)) hit(e, I_KICK, s == 0 ? 1.0f : .8f, s, .5f);
        if (s == 4 || s == 12) hit(e, I_SNARE, 1.0f, s, .48f);
        if (fillbar && (s == 14 || s == 15)) hit(e, I_SNARE, .45f, s, .48f);
        if ((s & 1) == 0) hit(e, I_HAT, (s & 3) == 0 ? .9f : .6f, s, .62f);
        else if (rnd(e) < .15f) hit(e, I_HAT, .35f, s, .62f);
        break;
    case 2: /* brushes */
        if (s == 0 || s == 8) hit(e, I_KICK, .5f, s, .5f);
        if (s == 4 || s == 12) hit(e, I_SNARE, .55f, s, .45f);
        if (s == 0 || s == 4 || s == 8 || s == 12) note_on(e, I_HAT, 60, .8f * m->drums, 0.2f, .6f, tdelay(e, s));
        if (s == 6 || s == 14) hit(e, I_HAT, .55f, s, .6f);
        if (fillbar && s == 15) hit(e, I_SNARE, .3f, s, .45f);
        break;
    case 3: /* soft four on the floor */
        if ((s & 3) == 0) hit(e, I_KICK, 1.0f, s, .5f);
        if (s == 4 || s == 12) hit(e, I_SNARE, .75f, s, .5f);
        if ((s & 3) == 2) hit(e, I_HAT, .9f, s, .6f);
        else if ((s & 1) && rnd(e) < .4f) hit(e, I_HAT, .35f, s, .4f);
        if (fillbar && s >= 12 && (s & 1)) hit(e, I_SNARE, .35f + .05f * (s - 12), s, .5f);
        break;
    case 4: /* minimal pulse */
        if (s == 0 || s == 8) hit(e, I_KICK, .8f, s, .5f);
        if ((s & 1) == 0) hit(e, I_HAT, (s & 3) == 2 ? .7f : .35f, s, .58f);
        if (s == 12 && e->drum_var == 3) hit(e, I_SNARE, .4f, s, .5f);
        break;
    case 5: /* pop / city pop groove */
        if (s == 0 || s == 10 || (s == 7 && e->drum_var >= 2) || (s == 8 && e->drum_var < 2)) hit(e, I_KICK, s == 0 ? 1.0f : .8f, s, .5f);
        if (s == 4 || s == 12) hit(e, I_SNARE, 1.0f, s, .5f);
        if (s == 14 && (e->drum_var & 1)) note_on(e, I_HAT, 60, .7f * m->drums, 0.2f, .62f, tdelay(e, s));
        else hit(e, I_HAT, (s & 1) ? .4f : ((s & 3) == 2 ? .85f : .6f), s, .62f);
        if (fillbar && s >= 13) hit(e, I_SNARE, .4f + .1f * (s - 13), s, .45f);
        break;
    case 6: /* bossa nova: rim clave, soft kick, shaker */
        if (s == 0 || s == 3 || s == 6 || s == 10 || s == 13) hit(e, I_SNARE, .3f, s, .42f);
        if (s == 0 || s == 4 || s == 8 || s == 12) hit(e, I_KICK, s == 0 || s == 8 ? .55f : .35f, s, .5f);
        hit(e, I_HAT, (s & 1) ? .3f : .5f, s, .65f);
        break;
    case 7: /* house */
        if ((s & 3) == 0) hit(e, I_KICK, 1.0f, s, .5f);
        if (s == 4 || s == 12) hit(e, I_SNARE, .8f, s, .52f);
        if ((s & 3) == 2) note_on(e, I_HAT, 60, .75f * m->drums, 0.2f, .62f, tdelay(e, s));
        else hit(e, I_HAT, (s & 1) ? .25f : .35f, s, .4f);
        if (fillbar && s >= 12) hit(e, I_SNARE, .3f + .12f * (s - 12), s, .5f);
        break;
    case 8: { /* tabla, teentaal-like: one stroke per 8th note */
        static const char A[8] = {'D','N','N','D','D','N','N','D'};   /* Dha Dhin Dhin Dha ... */
        static const char B[8] = {'D','T','T','A','A','N','N','D'};   /* Dha Tin Tin Ta Ta Dhin Dhin Dha */
        if ((s & 1) == 0) {
            char c = (e->bar & 1) ? B[s >> 1] : A[s >> 1];
            switch (c) {
            case 'D': hit(e, I_TABLA_LO, 1.0f, s, .45f); hit(e, I_TABLA_HI, .9f, s, .55f); break;
            case 'N': hit(e, I_TABLA_LO, .6f, s, .45f); hit(e, I_TABLA_HI, -.7f, s, .55f); break;
            case 'T': hit(e, I_TABLA_HI, -.6f, s, .55f); break;
            default:  hit(e, I_TABLA_HI, .8f, s, .55f); break;
            }
        } else if (rnd(e) < 0.25f * eff_energy(e)) hit(e, I_TABLA_HI, .3f, s, .6f);
        break;
    }
    case 9: /* bodhran (3/4) */
        if (s == 0) hit(e, I_KICK, .8f, s, .5f);
        else if (s == 6 && (e->drum_var & 1)) hit(e, I_KICK, .35f, s, .5f);
        else if (s == 8) hit(e, I_KICK, .5f, s, .5f);
        if (s == 4 || (s == 10 && rnd(e) < .5f)) hit(e, I_SNARE, .22f, s, .45f);
        break;
    case 11: /* anime / J-pop rock */
        if (s == 0 && ((e->bar % 8) == 0 || (e->bar % 4 == 0 && e->drum_var == 2))) hit(e, I_CRASH, .9f, s, .4f);
        if (s == 0 || s == 8 || s == 10 || (s == 3 && e->drum_var == 1) || (s == 7 && e->drum_var == 3)) hit(e, I_KICK, s == 0 ? 1.0f : .85f, s, .5f);
        if (s == 4 || s == 12) hit(e, I_SNARE, 1.0f, s, .5f);
        if (fillbar && s >= 12) hit(e, I_SNARE, .45f + .12f * (s - 12), s, .5f);
        else if ((s & 1) == 0) hit(e, I_HAT, (s & 3) == 0 ? .75f : .5f, s, .64f);
        break;
    case 10: /* cinematic timpani */
        if (s == 0 && (e->bar & 1) == 0) hit(e, I_TIMPANI, .9f, s, .5f);
        else if (s == 8 && rnd(e) < .4f) hit(e, I_TIMPANI, .5f, s, .5f);
        if (fillbar && s >= 8) hit(e, I_TIMPANI, .2f + .09f * (s - 8), s, .5f);
        break;
    }
    /* lively energy: extra ghost hats */
    if (m->drum_style != 8 && m->drum_style != 10 && m->drum_style != 9 && (s & 1) && eff_energy(e) > 0.7f &&
        rnd(e) < (eff_energy(e) - 0.7f) * 1.2f)
        hit(e, I_HAT, .3f, s, .38f);
}

static void do_drone(Engine *e, int s)
{
    const Mood *m = e->m;
    int sa;
    if (m->drone <= 0 || !(e->parts & PART_CHORDS)) return;
    if (s != 0 && s != 4 && s != 8 && s != 12) return;
    e->cur_part = PART_CHORDS;
    sa = place(e->key_root, 43);
    if (s == 0) note_on(e, I_TANPURA, (float)(sa - 5), m->drone, 3.0f, .4f, 0.0f);       /* Pa below */
    else if (s == 12) note_on(e, I_TANPURA, (float)(sa - 12), m->drone * .9f, 3.0f, .5f, 0.0f);
    else note_on(e, I_TANPURA, (float)sa, m->drone * .85f, 3.0f, s == 4 ? .55f : .6f, 0.0f);
}

static void do_arp(Engine *e, int s)
{
    const Mood *m = e->m;
    int every = m->arp_style == 1 ? 1 : 2, idx, n, t, inst = ARP_INST(m), lo;
    float vel, dur;
    if (!e->arp_on || m->arp <= 0 || !(e->parts & PART_CHORDS)) return;
    if (eff_energy(e) < 0.3f) every *= 2;
    if (s % every) return;
    if (m->arp_style == 3 && s != 0 && rnd(e) > 0.38f) return;   /* sparse koto / guzheng */
    e->cur_part = PART_CHORDS;
    idx = e->arp_pat[e->arp_count++ & 7];
    t = idx % 4;
    lo = m->arp_base ? m->arp_base : inst == I_PIANO ? 48 : (inst == I_KOTO || inst == I_HARP) ? 55 : inst == I_MUSICBOX ? 72 : 60;
    n = place(e->tones[t], lo) + 12 * (idx / 4);
    vel = m->arp * ((s & 3) == 0 ? 0.85f : 0.55f) * (0.9f + 0.2f * rnd(e));
    dur = step_sec(e) * every * 1.3f;
    if (inst == I_PIANO) { dur = step_sec(e) * (every == 1 ? 2.5f : 6.0f); vel *= 0.75f; }
    if (inst == I_KOTO || inst == I_HARP) dur = step_sec(e) * 8.0f;
    if (inst == I_MUSICBOX) { dur = step_sec(e) * 6.0f; vel *= 0.8f; }
    if (inst == I_SQUARE) { dur = step_sec(e) * 0.8f; vel *= 0.6f; }
    note_on(e, inst, (float)n, vel, dur, (e->arp_count & 1) ? .35f : .65f, tdelay(e, s));
}

static void do_melody(Engine *e, int s)
{
    const Mood *m = e->m;
    int pos, deg, j, next, len = 2 * e->spb, oct, mi = m->mel_inst;
    float dur, maxdur;
    if (s == 0 && (e->bar & 1) == 0) {
        if (e->mot_rep >= 4 || (e->mot_rep > 0 && rnd(e) < 0.1f)) { gen_motif(e); e->mot_rep = 0; }
        else if (e->mot_rep == 2) mutate_motif(e);
        e->mel_rest = rnd(e) < 0.3f;
        e->mot_rep++;
    }
    if (!e->mel_on || e->mel_rest || !(e->parts & PART_MELODY)) return;
    pos = (e->bar & 1) * e->spb + s;
    if (!e->mot_on[pos]) return;
    e->cur_part = PART_MELODY;
    deg = e->mot_deg[pos];
    if ((s & 3) == 0 && !is_chord_degree(e, deg)) {
        if (is_chord_degree(e, deg + 1)) deg++;
        else if (is_chord_degree(e, deg - 1)) deg--;
    }
    next = 8;
    for (j = 1; j <= 8 && pos + j < len; j++) if (e->mot_on[pos + j]) { next = j; break; }
    maxdur = (mi == I_PLUCK || mi == I_SQUARE || mi == I_MUSICBOX || mi == I_HARP) ? 6.0f :
             (mi == I_FLUTE || mi == I_DIZI || mi == I_HORN || mi == I_SITAR) ? 12.0f : 8.0f;
    dur = (next < maxdur ? next : maxdur) * step_sec(e) * 0.95f;
    oct = m->mel_oct == -1 ? 0 : m->mel_oct ? m->mel_oct : (mi == I_BELL || mi == I_MUSICBOX) ? 24 : 12;   /* -1 = low */
    {
        float vel = m->mel * (0.6f + 0.25f * rnd(e)), pan = 0.4f + 0.2f * rnd(e), dl = tdelay(e, s);
        int note = deg_to_midi(e, deg) + oct;
        note_on(e, mi, (float)note, vel, dur, pan, dl);
        if (m->mel_double) note_on(e, m->mel_double, (float)(note + 12), vel * 0.45f, dur, 1.0f - pan, dl);
    }
}

static void final_chord(Engine *e)
{
    /* song ending: a long tonic chord */
    const Mood *m = e->m;
    int i, inst = m->keys > 0 ? KEYS_INST(m) : m->arp > 0 ? ARP_INST(m) : m->mel > 0 ? m->mel_inst : 0;
    build_tones(e, 0);
    e->cur_part = PART_CHORDS;
    if (m->pad > 0)
        for (i = 0; i < 4; i++) note_on(e, I_PAD, (float)place(e->tones[i], i ? 55 : 40), m->pad * 0.8f, 3.0f, 0.3f + 0.15f * i, 0.0f);
    if (inst && inst != I_SQUARE && inst != I_LEAD && inst != I_FLUTE && inst != I_DIZI && inst != I_HORN)
        for (i = 0; i < 4; i++) note_on(e, inst, (float)place(e->tones[i], 55), 0.5f, 4.0f, 0.3f + 0.15f * i, i * 0.07f);
    if (m->bass > 0) {
        e->cur_part = PART_BASS;
        note_on(e, BASS_INST(m), (float)place(e->tones[0], 36), m->bass * 0.6f, 3.0f, 0.5f, 0.0f);
    }
    if (m->drone > 0) note_on(e, I_TANPURA, (float)place(e->key_root, 43), m->drone, 4.0f, 0.5f, 0.0f);
}

static void composer_reset(Engine *e, double delay_sec, int key_root, int bpm, int prog);

static int calc_song_bars(Engine *e)
{
    float target = 170.0f + 70.0f * rnd(e);   /* about 3 - 4 minutes */
    int bars = (int)(target / bar_sec(e));
    bars = (bars / 4) * 4;
    return bars < 16 ? 16 : bars;
}

static void composer_step(Engine *e)
{
    int s = e->step;

    if (e->in_gap) {   /* silence between songs is over: start the next song */
        e->in_gap = 0;
        e->song_num++;
        if (e->locked) composer_reset(e, 0.0, e->key_root, e->bpm, e->prog_idx);
        else composer_reset(e, 0.0, -1, -1, -1);
        return;
    }

    /* tempo can change live */
    e->step_len = e->sr * 60.0 / (e->bpm * e->tempo_mul * e->req_day_tempo) / 4.0;

    if (s == 0) {
        if (e->songs && e->sbar >= e->song_bars) {   /* end of song */
            final_chord(e);
            e->in_gap = 1;
            e->next_step_at = e->pos + 6.5 * e->sr;
            return;
        }
        if (e->bar % 8 == 0 || e->bar == 4) new_section(e);
        else if (e->songs && e->sbar == e->song_bars - 2) update_layers(e);
        if (e->bars_left <= 0) { next_chord(e); e->bars_left = e->m->bars_per_chord; }
        e->bars_left--;
    }
    do_drums(e, s);
    do_bass(e, s);
    do_keys(e, s);
    do_drone(e, s);
    do_arp(e, s);
    do_melody(e, s);

    if (++e->step >= e->spb) { e->step = 0; e->bar++; e->sbar++; }
    e->next_step_at += e->step_len;
}

/* ------------------------------------------------------------------ */
/* Blending moods                                                       */
/* ------------------------------------------------------------------ */
static void normalize_mood(Mood *m)
{
    int i, j;
    if (m->bpm_lo <= 0) m->bpm_lo = 60;
    if (m->bpm_hi < m->bpm_lo) m->bpm_hi = m->bpm_lo;
    if (m->steps != 12) m->steps = 16;
    if (m->bars_per_chord <= 0) m->bars_per_chord = 1;
    if (m->master_cut <= 0) m->master_cut = 9000;
    if (m->pad_cut <= 0) m->pad_cut = 1200;
    if (m->gain <= 0) m->gain = 1.0f;
    if (m->rev_room <= 0) { m->rev_room = 0.7f; m->rev_damp = 0.5f; }
    for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) if (m->prog[i][j] < 0) m->prog[i][j] = 0;
}

static void apply_color(Mood *x, const Mood *C, int slot)
{
    if (mood_is_music(C) && mood_is_music(x)) {
        int compat = (C->steps == 12) == (x->steps == 12);
        int take_mel = 0, take_arp = 0;
        if (slot == 0) { take_mel = C->mel > 0; take_arp = C->arp > 0; }
        else if (C->arp > 0) take_arp = 1;     /* third mood: adds its accompaniment, keeps the 2nd's melody */
        else take_mel = C->mel > 0;
        if (take_mel) { x->mel = C->mel; x->mel_inst = C->mel_inst; x->mel_density = C->mel_density; x->mel_oct = C->mel_oct; x->mel_double = C->mel_double; }
        if (take_arp) { x->arp = C->arp; x->arp_style = C->arp_style; x->arp_inst = C->arp_inst; x->arp_base = C->arp_base; }
        if (C->drone > x->drone) x->drone = C->drone;
        if (x->keys <= 0 && C->keys > 0 && (C->keys_style == 3 || compat)) {
            x->keys = C->keys; x->keys_style = C->keys_style; x->keys_inst = C->keys_inst;
        }
        if (x->pad <= 0 && C->pad > 0) { x->pad = C->pad * 0.8f; x->pad_cut = C->pad_cut; }
        else if (C->pad > 0) x->pad = 0.5f * (x->pad + C->pad);
        x->rev_mix = 0.5f * (x->rev_mix + C->rev_mix);
        x->rev_room = 0.5f * (x->rev_room + C->rev_room);
        x->dly_fb = 0.5f * (x->dly_fb + C->dly_fb);
        x->master_cut = 0.5f * (x->master_cut + C->master_cut);
        if (C->wow > x->wow) x->wow = C->wow;
    } else if (!mood_is_music(x) && !mood_is_music(C)) {
        x->gain = 0.5f * (x->gain + C->gain);
    }
#define TMAX(f) if (C->f > x->f) x->f = C->f
    TMAX(rain); TMAX(vinyl); TMAX(air); TMAX(stream); TMAX(birds); TMAX(fire);
    TMAX(ocean); TMAX(wind); TMAX(thunder); TMAX(insects);
    if (C->noise > x->noise) { x->noise = C->noise; x->noise_color = C->noise_color; }
#undef TMAX
}

static void build_mix(Engine *e)
{
    int list[3], n = 0, i, base = -1, slot = 0;
    Mood *x = &e->mix;
    list[n++] = e->mood;
    if (e->blend >= 0 && e->blend != e->mood) list[n++] = e->blend;
    if (e->blend2 >= 0 && e->blend2 != e->mood && e->blend2 != e->blend) list[n++] = e->blend2;
    /* the caller holds the custom-mood lock */
    for (i = 0; i < n; i++) if (list[i] >= MOOD_COUNT && custom_index(list[i]) < 0) list[i] = 0;   /* deleted meanwhile */
    for (i = 0; i < n && base < 0; i++) if (mood_is_music(def_of(list[i]))) base = list[i];
    if (base < 0) base = e->mood;
    e->base = base;
    *x = *def_of(base);
    for (i = 0; i < n; i++) {
        if (list[i] == base) continue;
        apply_color(x, def_of(list[i]), mood_is_music(def_of(list[i])) ? slot++ : 0);
    }
    normalize_mood(x);
    e->m = x;
    e->scale = &SCALES[x->scale];
    e->spb = x->steps;
    e->rev_fb = x->rev_room * 0.28f + 0.7f;
    e->rev_damp = x->rev_damp;
}

static void composer_reset(Engine *e, double delay_sec, int key_root, int bpm, int prog)
{
    const Mood *m = e->m;
    e->bpm = bpm > 0 ? bpm : m->bpm_lo + rndi(e, m->bpm_hi - m->bpm_lo + 1);
    e->step_len = e->sr * 60.0 / (e->bpm * e->tempo_mul * e->req_day_tempo) / 4.0;
    e->key_root = key_root > 0 ? key_root : 45 + rndi(e, 12);
    e->prog_idx = e->next_prog = (prog >= 0 && prog < 4) ? prog : rndi(e, 4);
    e->chord_idx = 3;
    e->bars_left = 0;
    e->bar = 0;
    e->sbar = 0;
    e->step = 0;
    e->arp_count = 0;
    e->in_gap = 0;
    e->last_sitar = 0;
    e->song_bars = calc_song_bars(e);
    e->next_step_at = e->pos + delay_sec * e->sr;
    e->dl_target = (float)(e->step_len * 3.0);   /* dotted 8th */
    if (e->dl_target > e->dl_len - 4) e->dl_target = (float)(e->dl_len - 4);
}

/* ------------------------------------------------------------------ */
/* Effects                                                             */
/* ------------------------------------------------------------------ */
static void fx_clear(Engine *e)
{
    int c, i;
    for (c = 0; c < 2; c++) {
        for (i = 0; i < 8; i++) { memset(e->comb[c][i], 0, sizeof(float) * e->comb_len[c][i]); e->comb_store[c][i] = 0; }
        for (i = 0; i < 4; i++) memset(e->ap[c][i], 0, sizeof(float) * e->ap_len[c][i]);
        memset(e->dl[c], 0, sizeof(float) * e->dl_len);
        e->dl_lp[c].ic1 = e->dl_lp[c].ic2 = 0;
    }
}

static inline float reverb_ch(Engine *e, int c, float in)
{
    int i;
    float out = 0.0f;
    for (i = 0; i < 8; i++) {
        float *b = e->comb[c][i];
        int p = e->comb_pos[c][i];
        float y = b[p];
        e->comb_store[c][i] = y * (1.0f - e->rev_damp) + e->comb_store[c][i] * e->rev_damp;
        b[p] = in + e->comb_store[c][i] * e->rev_fb;
        if (++p >= e->comb_len[c][i]) p = 0;
        e->comb_pos[c][i] = p;
        out += y;
    }
    for (i = 0; i < 4; i++) {
        float *b = e->ap[c][i];
        int p = e->ap_pos[c][i];
        float bo = b[p];
        b[p] = out + bo * 0.5f;
        out = bo - out;
        if (++p >= e->ap_len[c][i]) p = 0;
        e->ap_pos[c][i] = p;
    }
    return out;
}

static inline float delay_read(Engine *e, int c)
{
    float rp = (float)e->dl_wpos - e->dl_time, fr;
    int i0, i1;
    while (rp < 0) rp += (float)e->dl_len;
    i0 = (int)rp;
    if (i0 >= e->dl_len) i0 = 0;
    fr = rp - (float)i0;
    i1 = i0 + 1 >= e->dl_len ? 0 : i0 + 1;
    return e->dl[c][i0] + (e->dl[c][i1] - e->dl[c][i0]) * fr;
}

/* ------------------------------------------------------------------ */
/* Background sounds                                                    */
/* ------------------------------------------------------------------ */
static void textures(Engine *e, float *pL, float *pR)
{
    const Mood *m = e->m;
    float sr = (float)e->sr, tL = 0, tR = 0, k = 1.0f - expf(-1.0f / (2.0f * sr));

    e->rain_s    += (m->rain    - e->rain_s)    * k;
    e->vinyl_s   += (m->vinyl   - e->vinyl_s)   * k;
    e->air_s     += (m->air     - e->air_s)     * k;
    e->stream_s  += (m->stream  - e->stream_s)  * k;
    e->birds_s   += (m->birds   - e->birds_s)   * k;
    e->fire_s    += (m->fire    - e->fire_s)    * k;
    e->ocean_s   += (m->ocean   - e->ocean_s)   * k;
    e->wind_s    += (m->wind    - e->wind_s)    * k;
    e->thunder_s += (m->thunder - e->thunder_s) * k;
    e->insects_s += (m->insects - e->insects_s) * k;
    e->noise_s   += (m->noise   - e->noise_s)   * k;
    e->tex_lfo = wrap1(e->tex_lfo + 0.07f / sr);
    e->tex_count++;

    if (e->rain_s > 0.001f) {
        float w = noise(e), p, r;
        int d;
        p = pink_next(e->pink, w);
        p = svf_run(&e->rain_hp, &e->rain_hpc, p, 2);
        p = svf_run(&e->rain_lp, &e->rain_lpc, p, 0);
        r = p * 0.055f * (0.8f + 0.2f * sinf(TWO_PI_F * e->tex_lfo));
        if (rnd(e) < 18.0f * (e->rain_s > 1.0f ? e->rain_s : 1.0f) / sr) {
            d = rndi(e, 4);
            e->drop_c[d] = svf_make(1800.0f + 3500.0f * rnd(e), sr, 0.06f);
            e->drop_pan[d] = rnd(e);
            e->drop[d].ic1 += (0.02f + 0.06f * rnd(e) * rnd(e));
        }
        for (d = 0; d < 4; d++) {
            float ds = svf_run(&e->drop[d], &e->drop_c[d], 0.0f, 1) * 0.25f;
            tL += ds * (1.0f - e->drop_pan[d]);
            tR += ds * e->drop_pan[d];
        }
        tL += r * e->rain_s;
        tR += r * e->rain_s * 0.95f + p * 0.004f * e->rain_s;
    }
    if (e->vinyl_s > 0.001f) {
        float c = 0.0f, h;
        if (rnd(e) < 7.0f / sr) c = (rnd(e) < .5f ? 1.0f : -1.0f) * (0.1f + 0.5f * rnd(e) * rnd(e));
        c = svf_run(&e->crack_hp, &e->crack_c, c, 2);
        h = svf_run(&e->hiss_lp, &e->hiss_c, noise(e), 0) * 0.006f;
        tL += (c * 0.35f + h) * e->vinyl_s;
        tR += (c * 0.30f + h) * e->vinyl_s;
    }
    if (e->air_s > 0.001f) {
        float a;
        e->brown = e->brown * 0.995f + noise(e) * 0.05f;
        a = svf_run(&e->air_lp, &e->air_c, e->brown, 0);
        a *= 0.09f * (0.35f + 0.65f * (0.5f + 0.5f * sinf(TWO_PI_F * e->tex_lfo * 1.3f)));
        tL += a * e->air_s;
        tR += a * e->air_s * 0.9f;
    }
    if (e->stream_s > 0.001f) {
        float w = noise(e), base;
        int bI;
        base = svf_run(&e->brook_hp, &e->brook_hpc, w, 2);
        base = svf_run(&e->brook_lp, &e->brook_lpc, base, 0);
        base *= 0.10f * (0.75f + 0.25f * sinf(TWO_PI_F * e->tex_lfo * 3.1f) * sinf(TWO_PI_F * e->tex_lfo * 7.3f));
        tL += base * e->stream_s;
        tR += svf_run(&e->brook_lp2, &e->brook_lpc, w * 0.08f, 1) * e->stream_s;
        if (rnd(e) < 45.0f / sr) {
            for (bI = 0; bI < 10; bI++) if (e->bub[bI].amp <= 0.0f) break;
            if (bI < 10) {
                Bubble *u = &e->bub[bI];
                float r = rnd(e);
                u->f = 350.0f + 1400.0f * r * r;
                u->fmul = powf(2.0f, 1.0f / (0.025f * sr));
                u->amp = 0.010f + 0.025f * rnd(e);
                u->dec = expf(-1.0f / ((0.008f + 0.012f * rnd(e)) * sr));
                u->pan = 0.2f + 0.6f * rnd(e);
                u->ph = 0.0f;
            }
        }
        for (bI = 0; bI < 10; bI++) {
            Bubble *u = &e->bub[bI];
            float bs;
            if (u->amp <= 0.0f) continue;
            u->ph = wrap1(u->ph + u->f / sr);
            u->f *= u->fmul;
            bs = sinf(TWO_PI_F * u->ph) * u->amp * e->stream_s;
            u->amp *= u->dec;
            if (u->amp < 1e-5f) u->amp = 0.0f;
            tL += bs * (1.0f - u->pan);
            tR += bs * u->pan;
        }
    }
    if (e->birds_s > 0.001f) {
        int bI;
        float bsum = 0.0f;
        for (bI = 0; bI < 3; bI++) {
            Bird *bd = &e->bird[bI];
            float x, f, bs, env;
            if (!bd->active) {
                if (rnd(e) < 1.0f / (5.0f * sr)) {
                    bd->active = 1;
                    bd->left = 2 + rndi(e, 5);
                    bd->base = 2400.0f + 2800.0f * rnd(e);
                    bd->type = rndi(e, 3);
                    bd->amp = 0.025f + 0.03f * rnd(e);
                    bd->pan = 0.1f + 0.8f * rnd(e);
                    bd->t = 0; bd->wait = 0; bd->len = 0;
                }
                continue;
            }
            if (bd->wait > 0) { bd->wait--; continue; }
            if (bd->t == 0) bd->len = (int)((0.035f + 0.07f * rnd(e)) * sr);
            bd->t++;
            x = (float)bd->t / (float)bd->len;
            if (bd->type == 0) f = bd->base * (1.3f - 0.5f * x);
            else if (bd->type == 1) f = bd->base * (0.8f + 0.6f * x);
            else f = bd->base * (1.0f + 0.08f * sinf(TWO_PI_F * 28.0f * bd->t / sr));
            bd->ph = wrap1(bd->ph + f / sr);
            env = sinf(PI_F * x);
            bs = sinf(TWO_PI_F * bd->ph) * env * env * bd->amp * e->birds_s;
            tL += bs * (1.0f - bd->pan);
            tR += bs * bd->pan;
            bsum += bs;
            if (bd->t >= bd->len) {
                bd->t = 0;
                bd->wait = (int)((0.03f + 0.08f * rnd(e)) * sr);
                if (--bd->left <= 0) bd->active = 0;
            }
        }
        e->tex_rev += bsum;
    }
    if (e->fire_s > 0.001f) {
        float roar;
        int c;
        e->fire_brown = e->fire_brown * 0.996f + noise(e) * 0.04f;
        roar = svf_run(&e->fire_lp, &e->fire_lpc, e->fire_brown, 0) *
               0.25f * (0.8f + 0.2f * sinf(TWO_PI_F * e->tex_lfo * 2.3f));
        if (rnd(e) < 12.0f / sr) {
            float r = rnd(e);
            c = rndi(e, 2);
            e->crk_env[c] = 0.15f + 0.85f * r * r * r;
            e->crk_c[c] = svf_make(900.0f + 4500.0f * rnd(e), sr, 0.5f);
            e->crk_pan[c] = rnd(e);
            e->crk_dec[c] = expf(-1.0f / ((0.003f + 0.008f * rnd(e)) * sr));
        }
        for (c = 0; c < 2; c++) {
            float cs;
            if (e->crk_env[c] < 1e-4f) continue;
            cs = svf_run(&e->crk_f[c], &e->crk_c[c], noise(e), 1) * e->crk_env[c] * 0.2f;
            e->crk_env[c] *= e->crk_dec[c];
            tL += cs * (1.0f - e->crk_pan[c]) * e->fire_s;
            tR += cs * e->crk_pan[c] * e->fire_s;
        }
        tL += roar * e->fire_s;
        tR += roar * e->fire_s * 0.95f;
    }
    if (e->ocean_s > 0.001f) {
        int c;
        for (c = 0; c < 2; c++) {
            float x, env, p;
            e->wave_t[c] += 1.0f / sr;
            if (e->wave_t[c] >= e->wave_len[c]) { e->wave_t[c] = 0.0f; e->wave_len[c] = 7.0f + 5.0f * rnd(e); }
            x = e->wave_t[c] / e->wave_len[c];
            env = x < 0.55f ? (x / 0.55f) * (x / 0.55f) : expf(-(x - 0.55f) * 7.0f);
            if ((e->tex_count & 31) == c) e->ocean_lpc[c] = svf_make(250.0f + 2200.0f * env, sr, 0.9f);
            p = pink_next(c ? e->pink3 : e->pink2, noise(e));
            p = svf_run(&e->ocean_lp[c], &e->ocean_lpc[c], p, 0) * (0.2f + 0.8f * env) * 0.6f * e->ocean_s;
            if (c) tR += p; else tL += p;
        }
    }
    if (e->wind_s > 0.001f) {
        float p, s0, s1, amp;
        if (--e->gust_timer <= 0) {
            e->gust_target = 0.15f + 0.85f * rnd(e);
            e->gust_timer = (int)((1.5f + 3.5f * rnd(e)) * sr);
        }
        e->gust += (e->gust_target - e->gust) / (1.2f * sr);
        if ((e->tex_count & 63) == 5) {
            e->wind_c[0] = svf_make(220.0f + 650.0f * e->gust, sr, 0.5f);
            e->wind_c[1] = svf_make((220.0f + 650.0f * e->gust) * 1.15f, sr, 0.5f);
        }
        p = pink_next(e->pink4, noise(e));
        amp = (0.08f + 0.3f * e->gust) * 1.6f * e->wind_s;
        s0 = svf_run(&e->wind_bp[0], &e->wind_c[0], p, 1);
        s1 = svf_run(&e->wind_bp[1], &e->wind_c[1], p, 1);
        tL += s0 * amp;
        tR += s1 * amp;
    }
    if (e->thunder_s > 0.001f) {
        if (!e->th_active && rnd(e) < 1.0f / (30.0f * sr)) {
            e->th_active = 1;
            e->th_t = 0;
            e->th_len = (int)((4.0f + 3.0f * rnd(e)) * sr);
            e->th_amp = 0.5f + 0.5f * rnd(e);
            e->th_crack = rnd(e) < 0.6f;
        }
        if (e->th_active) {
            float t = e->th_t / sr, env, r;
            env = t < 0.35f ? t / 0.35f : expf(-(t - 0.35f) / 1.6f);
            e->th_mod += (rnd(e) - e->th_mod) * 0.0008f;
            e->th_brown = e->th_brown * 0.998f + noise(e) * 0.05f;
            r = svf_run(&e->th_lp, &e->th_lpc, e->th_brown, 0) * env * (0.5f + e->th_mod) * e->th_amp * 0.07f;
            if (e->th_crack && t < 0.5f)
                r += svf_run(&e->th_bp, &e->th_bpc, noise(e), 1) * expf(-t / 0.08f) * 0.016f * e->th_amp;
            r *= e->thunder_s;
            tL += r;
            tR += r * 0.9f;
            if (++e->th_t > e->th_len) e->th_active = 0;
        }
    }
    if (e->insects_s > 0.001f) {
        float swell, pulse, cs, ph;
        e->cic_ph += 1.0f / (14.0f * sr);
        if (e->cic_ph >= 1.0f) e->cic_ph -= 1.0f;
        swell = sinf(PI_F * e->cic_ph);
        swell *= swell;
        e->cic_mod = wrap1(e->cic_mod + 95.0f / sr);
        pulse = 0.5f + 0.5f * sinf(TWO_PI_F * e->cic_mod);
        cs = svf_run(&e->cic_bp, &e->cic_c, noise(e), 1) * pulse * (0.15f + 0.85f * swell) * 0.10f * e->insects_s;
        tL += cs;
        tR += cs * 0.7f;
        /* crickets: groups of 3 short chirps */
        if (e->crk_wait > 0) e->crk_wait--;
        else {
            int pl = (int)(0.022f * sr), p = e->crk_t / pl;
            float inp = (float)(e->crk_t % pl) / pl, env = inp < 0.6f ? sinf(PI_F * inp / 0.6f) : 0.0f;
            e->crk_ph = wrap1(e->crk_ph + 4400.0f / sr);
            ph = sinf(TWO_PI_F * e->crk_ph) * env * 0.02f * e->insects_s;
            tL += ph * 0.4f;
            tR += ph;
            if (++e->crk_t >= 3 * pl || p >= 3) { e->crk_t = 0; e->crk_wait = (int)((0.6f + 0.6f * rnd(e)) * sr); }
        }
    }
    if (e->noise_s > 0.001f) {
        int c;
        for (c = 0; c < 2; c++) {
            float w = noise(e), n;
            switch (m->noise_color) {
            case 0:
                e->nz_brown[c] = e->nz_brown[c] * 0.998f + w * 0.035f;
                n = e->nz_brown[c] * 0.16f;
                break;
            case 1:
                n = pink_next(e->pinkn[c], w) * 0.29f;
                break;
            default:
                n = svf_run(&e->nz_lp[c], &e->nz_lpc, w, 0) * 0.125f;
                break;
            }
            n *= e->noise_s;
            if (c) tR += n; else tL += n;
        }
    }
    *pL += tL * e->amb_s;
    *pR += tR * e->amb_s;
}

/* ------------------------------------------------------------------ */
/* Public API                                                          */
/* ------------------------------------------------------------------ */
Engine *engine_create(int sr, unsigned seed)
{
    static const int CT[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
    static const int AT[4] = {556, 441, 341, 225};
    Engine *e = (Engine *)calloc(1, sizeof(Engine));
    int c, i;
    float scale = sr / 44100.0f, fsr = (float)sr;
    if (!e) return NULL;
    e->sr = sr;
    e->rng = seed ? seed : 0x12345u;
    for (c = 0; c < 2; c++) {
        for (i = 0; i < 8; i++) {
            e->comb_len[c][i] = (int)((CT[i] + c * 23) * scale);
            e->comb[c][i] = (float *)calloc(e->comb_len[c][i], sizeof(float));
        }
        for (i = 0; i < 4; i++) {
            e->ap_len[c][i] = (int)((AT[i] + c * 23) * scale);
            e->ap[c][i] = (float *)calloc(e->ap_len[c][i], sizeof(float));
        }
    }
    e->dl_len = (int)(DELAY_MAX_SEC * sr);
    e->dl[0] = (float *)calloc(e->dl_len, sizeof(float));
    e->dl[1] = (float *)calloc(e->dl_len, sizeof(float));
    e->dl_lpc = svf_make(3000.0f, fsr, 1.4f);

    e->rain_hpc = svf_make(500.0f, fsr, 1.4f);
    e->rain_lpc = svf_make(3200.0f, fsr, 1.4f);
    for (i = 0; i < 4; i++) e->drop_c[i] = svf_make(2000.0f, fsr, 0.08f);
    e->crack_c = svf_make(1500.0f, fsr, 1.4f);
    e->hiss_c = svf_make(5000.0f, fsr, 1.4f);
    e->air_c = svf_make(350.0f, fsr, 1.4f);
    e->brook_hpc = svf_make(250.0f, fsr, 1.4f);
    e->brook_lpc = svf_make(1400.0f, fsr, 1.2f);
    e->fire_lpc = svf_make(450.0f, fsr, 1.2f);
    for (c = 0; c < 2; c++) {
        e->crk_c[c] = svf_make(2000.0f, fsr, 0.5f);
        e->ocean_lpc[c] = svf_make(400.0f, fsr, 0.9f);
        e->wave_len[c] = 8.0f + 3.0f * c;
        e->wave_t[c] = 3.0f * c;
        e->wind_c[c] = svf_make(400.0f, fsr, 0.5f);
    }
    e->th_lpc = svf_make(140.0f, fsr, 1.0f);
    e->th_bpc = svf_make(1300.0f, fsr, 0.9f);
    e->cic_c = svf_make(5200.0f, fsr, 0.25f);
    e->nz_lpc = svf_make(9000.0f, fsr, 1.2f);
    e->th_mod = 0.5f;

    e->req_ambience = 0.5f;
    e->amb_s = e->amb_target = 1.0f;
    e->req_energy = e->energy = 0.5f;
    e->req_tempo = e->tempo_mul = 1.0f;
    e->req_day_bright = 1.0f; e->req_day_energy = 0.0f; e->req_day_tempo = 1.0f;
    e->req_parts = e->parts = PART_ALL;
    e->wow_mul = 1.0f;
    e->req_volume = 0.7f;
    e->vol_s = 0.7f;
    e->mood = 0; e->blend = -1; e->blend2 = -1;
    e->pend_key = e->pend_bpm = e->pend_prog = -1;
    e->playing = e->req_playing = 0;
    e->sh_playing = 0; e->sh_parts = PART_ALL; e->sh_lock = 0; e->sh_songs = 0;
    e->sh_volume = e->req_volume; e->sh_ambience = e->req_ambience; e->sh_energy = e->req_energy; e->sh_tempo = e->req_tempo;
    e->sh_day_bright = 1.0f; e->sh_day_energy = 0.0f; e->sh_day_tempo = 1.0f;
    e->silent = 1;
    def_lock();
    build_mix(e);
    def_unlock();
    composer_reset(e, 0.0, -1, -1, -1);
    e->dl_time = e->dl_target;
    e->mcut_s = e->m->master_cut;
    e->gain_s = e->m->gain;
    e->mlpc = svf_make(e->mcut_s, fsr, 1.2f);
    return e;
}

void engine_destroy(Engine *e)
{
    int c, i;
    if (!e) return;
    for (c = 0; c < 2; c++) {
        for (i = 0; i < 8; i++) free(e->comb[c][i]);
        for (i = 0; i < 4; i++) free(e->ap[c][i]);
        free(e->dl[c]);
    }
    free(e);
}

static void request(Engine *e, int kind, int mood, int blend, int blend2, int key, int bpm, int prog)
{
    unsigned w = e->rq_w;   /* only the UI thread writes rq_w */
    Req *r;
    if (w - __atomic_load_n(&e->rq_r, __ATOMIC_ACQUIRE) >= RQ_N) return;   /* full (64 waiting): never overwrite an unread request */
    r = &e->rq[w % RQ_N];
    r->kind = kind;
    r->mood = mood;
    r->blend = blend;
    r->blend2 = blend2;
    r->key = key;
    r->bpm = bpm;
    r->prog = prog;
    __atomic_store_n(&e->rq_w, w + 1, __ATOMIC_RELEASE);   /* publish after the fields are written */
}

void engine_set_mood(Engine *e, int mood)
{
    if (engine_mood_valid(mood)) request(e, RQ_MOOD, mood, -1, -1, -1, -1, -1);
}
static int valid_blend(int b) { return engine_mood_valid(b) ? b : -1; }
void engine_set_blends(Engine *e, int b1, int b2) { request(e, RQ_BLEND, -1, valid_blend(b1), valid_blend(b2), -1, -1, -1); }
void engine_set_blend(Engine *e, int mood) { engine_set_blends(e, mood, -1); }
void engine_next(Engine *e) { request(e, RQ_NEXT, -1, -1, -1, -1, -1, -1); }
void engine_refresh(Engine *e) { request(e, RQ_REFRESH, -1, -1, -1, -1, -1, -1); }
void engine_chime(Engine *e, int kind) { request(e, RQ_CHIME, kind, -1, -1, -1, -1, -1); }
void engine_play_vibe(Engine *e, int mood, int blend, int blend2, int key_root, int bpm, int prog)
{
    if (engine_mood_valid(mood)) request(e, RQ_VIBE, mood, valid_blend(blend), valid_blend(blend2), key_root, bpm, prog);
}
void engine_set_playing(Engine *e, int playing) { st_i(&e->sh_playing, playing ? 1 : 0); }
void engine_set_volume(Engine *e, float v) { st_f(&e->sh_volume, clamp01(v)); }
void engine_set_ambience(Engine *e, float a) { st_f(&e->sh_ambience, clamp01(a)); }
void engine_set_energy(Engine *e, float x) { st_f(&e->sh_energy, clamp01(x)); }
void engine_set_tempo(Engine *e, float mul)
{
    if (mul < 0.85f) mul = 0.85f;
    if (mul > 1.15f) mul = 1.15f;
    if (!(mul == mul)) mul = 1.0f;
    st_f(&e->sh_tempo, mul);
}
void engine_set_parts(Engine *e, int mask) { st_i(&e->sh_parts, mask & PART_ALL); }
void engine_set_lock(Engine *e, int locked) { st_i(&e->sh_lock, locked ? 1 : 0); }
void engine_set_songs(Engine *e, int on) { st_i(&e->sh_songs, on ? 1 : 0); }
void engine_set_daytime(Engine *e, float brightness, float energy_bias, float tempo_mul)
{
    st_f(&e->sh_day_bright, clampf(brightness, 0.3f, 1.5f));
    st_f(&e->sh_day_energy, clampf(energy_bias, -0.5f, 0.5f));
    st_f(&e->sh_day_tempo, clampf(tempo_mul, 0.5f, 1.5f));
}

void engine_get_info(Engine *e, EngineInfo *info)
{
    info->mood = ld_i(&e->i_mood);
    info->blend = ld_i(&e->i_blend);
    info->blend2 = ld_i(&e->i_blend2);
    info->bpm = ld_i(&e->i_bpm);
    info->key_root = ld_i(&e->i_key);
    info->key_pc = ld_i(&e->i_key) % 12;
    info->minor = ld_i(&e->i_minor);
    info->base_bpm = ld_i(&e->i_base_bpm);
    info->prog = ld_i(&e->i_prog);
    info->playing = ld_i(&e->i_playing);
    info->is_music = ld_i(&e->i_music);
    info->has_ambience = ld_i(&e->i_amb);
    info->song_num = ld_i(&e->i_song);
    info->in_gap = ld_i(&e->i_gap);
    info->song_pos = ld_f(&e->i_spos);
    info->song_len = ld_f(&e->i_slen);
    info->level = ld_f(&e->i_level);
}

int engine_scope(Engine *e, float *lr, int frames)
{
    int w = __atomic_load_n(&e->scope_w, __ATOMIC_ACQUIRE), i, start;
    if (frames > SCOPE_N / 2) frames = SCOPE_N / 2;   /* the audio thread writes ahead into the other half */
    start = (w - frames + SCOPE_N) & (SCOPE_N - 1);
    for (i = 0; i < frames; i++) {
        int k = (start + i) & (SCOPE_N - 1);
        lr[2 * i] = ld_f(&e->scope[2 * k]);
        lr[2 * i + 1] = ld_f(&e->scope[2 * k + 1]);
    }
    return frames;
}

int engine_note_events(Engine *e, unsigned *since, NoteEvent *out, int max)
{
    unsigned q = __atomic_load_n(&e->note_seq, __ATOMIC_ACQUIRE), s = *since, first, q2;
    int n = 0, i, drop;
    if (q - s > NOTE_N) s = q - NOTE_N;
    first = s;
    while (s != q && n < max) {
        const NoteEvent *ev = &e->notes[s % NOTE_N];
        out[n].seq = __atomic_load_n(&ev->seq, __ATOMIC_RELAXED);
        out[n].midi = ld_i(&ev->midi); out[n].inst = ld_i(&ev->inst); out[n].part = ld_i(&ev->part);
        out[n].vel = ld_f(&ev->vel); out[n].delay = ld_f(&ev->delay);
        n++; s++;
    }
    /* if the audio thread lapped us while copying, the oldest entries may be torn: drop them */
    q2 = __atomic_load_n(&e->note_seq, __ATOMIC_ACQUIRE);
    drop = (q2 - first > NOTE_N) ? (int)(q2 - first - NOTE_N) : 0;
    if (drop > n) drop = n;
    for (i = drop; i < n; i++) out[i - drop] = out[i];
    *since = s;
    return n - drop;
}

static const char *INST_NAMES[I_COUNT] = {"Pad", "Electric piano", "Bell", "Pluck", "Bass", "Kick", "Snare", "Hi-hat",
    "Synth lead", "Piano", "Koto", "Nylon guitar", "Flute", "Chiptune square", "Chiptune bass", "Horn", "Harp", "Music box",
    "Sitar", "Tanpura", "Tabla", "Tabla bass", "Timpani", "Dizi flute", "Crash"};
const char *engine_inst_name(int i) { return i >= 0 && i < I_COUNT ? INST_NAMES[i] : ""; }

int engine_mood_valid(int m) { return (m >= 0 && m < MOOD_COUNT) || custom_index(m) >= 0; }
int engine_mood_is_custom(int m) { return m >= CUSTOM_BASE && custom_index(m) >= 0; }
const char *engine_mood_name(int m) { return engine_mood_valid(m) ? def_of(m)->name : ""; }
const char *engine_mood_desc(int m) { return engine_mood_valid(m) ? def_of(m)->desc : ""; }
int engine_mood_category(int m) { return engine_mood_valid(m) ? def_of(m)->category : 0; }
int engine_mood_is_music(int m) { return engine_mood_valid(m) ? mood_is_music(def_of(m)) : 0; }
int engine_mood_has_ambience(int m) { return engine_mood_valid(m) ? mood_tex_sum(def_of(m)) > 0.0f : 0; }
unsigned engine_mood_color(int m) { return engine_mood_valid(m) ? def_of(m)->color : 0x888888; }

int engine_get_def(int id, MoodDef *out)
{
    if (!engine_mood_valid(id)) return 0;
    *out = *def_of(id);
    return 1;
}

/* Keep every field of a custom mood inside the ranges the composer and synth are built for.
 * Custom moods come from the editor and from the settings file, which a person could edit by hand,
 * so nothing here trusts its input: no NaN, no runaway reverb/echo feedback, no out-of-range table index. */
static float fin(float v, float lo, float hi, float def)
{
    if (!(v == v) || v > 1e30f || v < -1e30f) return def;   /* NaN or infinite */
    return v < lo ? lo : v > hi ? hi : v;
}
static int irange(int v, int lo, int hi, int def) { return v < lo || v > hi ? def : v; }
static void sanitize_def(MoodDef *d)
{
    int j, k;
    d->name[sizeof(d->name) - 1] = 0;
    d->desc[sizeof(d->desc) - 1] = 0;
    d->category = irange(d->category, 0, CATEGORY_COUNT - 1, 0);
    if (!(d->bpm_lo == 0 && d->bpm_hi == 0)) {   /* 0/0 = sounds only, no tempo */
        d->bpm_lo = irange(d->bpm_lo, 30, 220, 80);
        d->bpm_hi = irange(d->bpm_hi, d->bpm_lo, 240, d->bpm_lo);
    }
    d->swing = fin(d->swing, 0, 0.5f, 0);
    d->swing8 = d->swing8 != 0;
    d->steps = d->steps == 12 ? 12 : d->steps == 0 ? 0 : 16;   /* 0 means 16 */
    d->scale = irange(d->scale, 0, 6, 0);
    for (j = 0; j < 4; j++)
        for (k = 0; k < 4; k++) d->prog[j][k] = (signed char)irange(d->prog[j][k], 0, 13, 0);
    d->bars_per_chord = irange(d->bars_per_chord, 0, 8, 1);   /* 0 = 1 */
    d->pad = fin(d->pad, 0, 1.5f, 0); d->keys = fin(d->keys, 0, 1.5f, 0); d->arp = fin(d->arp, 0, 1.5f, 0);
    d->bass = fin(d->bass, 0, 1.5f, 0); d->drums = fin(d->drums, 0, 1.5f, 0); d->mel = fin(d->mel, 0, 1.5f, 0);
    d->drone = fin(d->drone, 0, 1.5f, 0);
    d->keys_style = irange(d->keys_style, 0, 5, 3);
    d->bass_style = irange(d->bass_style, 0, 8, 0);
    d->drum_style = irange(d->drum_style, 0, 11, 1);
    d->arp_style = irange(d->arp_style, 0, 3, 2);
    d->mel_inst = irange(d->mel_inst, 0, I_COUNT - 1, I_KEYS);
    d->keys_inst = irange(d->keys_inst, 0, I_COUNT - 1, 0);
    d->arp_inst = irange(d->arp_inst, 0, I_COUNT - 1, 0);
    d->bass_inst = irange(d->bass_inst, 0, I_COUNT - 1, 0);
    d->mel_double = irange(d->mel_double, 0, I_COUNT - 1, 0);
    d->arp_base = irange(d->arp_base, 0, 96, 0);
    d->mel_oct = irange(d->mel_oct, -1, 36, 0);
    d->mel_density = fin(d->mel_density, 0, 1, 0.3f);
    d->ninth = irange(d->ninth, -1, 1, 0);
    d->rev_mix = fin(d->rev_mix, 0, 1, 0.3f);
    d->rev_room = fin(d->rev_room, 0, 0.98f, 0.8f);     /* feedback >= 1 would grow forever */
    d->rev_damp = fin(d->rev_damp, 0, 1, 0.4f);
    d->dly_keys = fin(d->dly_keys, 0, 1, 0);
    d->dly_fb = fin(d->dly_fb, 0, 0.9f, 0);
    d->master_cut = d->master_cut == 0 ? 0 : fin(d->master_cut, 200, 20000, 9000);   /* 0 = no filter */
    d->pad_cut = d->pad_cut == 0 ? 0 : fin(d->pad_cut, 100, 12000, 1500);   /* 0 = default */
    d->wow = fin(d->wow, 0, 0.01f, 0);
    d->pluck_decay = fin(d->pluck_decay, 0, 4, 0);
    d->gain = fin(d->gain, 0.05f, 10, 1);
    d->rain = fin(d->rain, 0, 2, 0); d->vinyl = fin(d->vinyl, 0, 2, 0); d->air = fin(d->air, 0, 2, 0);
    d->stream = fin(d->stream, 0, 2, 0); d->birds = fin(d->birds, 0, 2, 0); d->fire = fin(d->fire, 0, 2, 0);
    d->ocean = fin(d->ocean, 0, 2, 0); d->wind = fin(d->wind, 0, 2, 0); d->thunder = fin(d->thunder, 0, 2, 0);
    d->insects = fin(d->insects, 0, 2, 0); d->noise = fin(d->noise, 0, 2, 0);
    d->noise_color = irange(d->noise_color, 0, 2, 0);
    d->color &= 0xFFFFFF;
    d->modulate = d->modulate != 0;
}

int engine_custom_save(int id, const MoodDef *def)
{
    int i = id >= 0 ? custom_index(id) : -1;
    def_lock();
    if (i < 0) {
        if (g_ncustom == g_custom_cap) {
            int cap = g_custom_cap ? g_custom_cap * 2 : 16;
            MoodDef *nd = (MoodDef *)realloc(g_custom, sizeof(MoodDef) * cap);
            int *ni = (int *)realloc(g_custom_id, sizeof(int) * cap);
            if (!nd || !ni) { def_unlock(); return -1; }
            g_custom = nd; g_custom_id = ni; g_custom_cap = cap;
        }
        i = g_ncustom++;
        if (id < CUSTOM_BASE) id = g_next_custom;
        if (id >= g_next_custom) g_next_custom = id + 1;
        g_custom_id[i] = id;
    }
    g_custom[i] = *def;
    sanitize_def(&g_custom[i]);
    def_unlock();
    return id;
}

void engine_custom_delete(int id)
{
    int i = custom_index(id);
    if (i < 0) return;
    def_lock();
    memmove(&g_custom[i], &g_custom[i + 1], sizeof(MoodDef) * (g_ncustom - i - 1));
    memmove(&g_custom_id[i], &g_custom_id[i + 1], sizeof(int) * (g_ncustom - i - 1));
    g_ncustom--;
    def_unlock();
}

int engine_custom_list(int *ids, int max)
{
    int i;
    for (i = 0; i < g_ncustom && i < max; i++) ids[i] = g_custom_id[i];
    return g_ncustom;
}

/* ---------------- text format for saving mood definitions ---------------- */
typedef struct { const char *key; int type; size_t off; } DefField;
enum { FT_INT, FT_FLOAT, FT_NAME, FT_DESC, FT_COLOR };
#define DI(k) {#k, FT_INT, offsetof(MoodDef, k)}
#define DF(k) {#k, FT_FLOAT, offsetof(MoodDef, k)}
static const DefField DEF_FIELDS[] = {
    {"name", FT_NAME, offsetof(MoodDef, name)}, {"desc", FT_DESC, offsetof(MoodDef, desc)}, {"color", FT_COLOR, offsetof(MoodDef, color)},
    DI(category), DI(bpm_lo), DI(bpm_hi), DF(swing), DI(swing8), DI(steps), DI(scale), DI(bars_per_chord),
    DF(pad), DF(keys), DF(arp), DF(bass), DF(drums), DF(mel), DF(drone),
    DI(keys_style), DI(bass_style), DI(drum_style), DI(arp_style), DI(mel_inst), DI(keys_inst), DI(arp_inst), DI(bass_inst),
    DI(arp_base), DI(mel_oct), DF(mel_density), DI(ninth), DF(rev_mix), DF(rev_room), DF(rev_damp), DF(dly_keys), DF(dly_fb),
    DF(master_cut), DF(pad_cut), DF(wow), DF(pluck_decay), DF(gain),
    DF(rain), DF(vinyl), DF(air), DF(stream), DF(birds), DF(fire), DF(ocean), DF(wind), DF(thunder), DF(insects), DF(noise),
    DI(noise_color), DI(mel_double), DI(modulate)};

void engine_def_to_text(const MoodDef *d, char *out, int n)
{
    int i, len = 0, j, k;
    const char *base = (const char *)d;
    out[0] = 0;
    for (i = 0; i < (int)(sizeof(DEF_FIELDS) / sizeof(DEF_FIELDS[0])) && len < n - 120; i++) {
        const DefField *f = &DEF_FIELDS[i];
        switch (f->type) {
        case FT_INT: len += snprintf(out + len, n - len, "%s=%d\n", f->key, *(const int *)(base + f->off)); break;
        case FT_FLOAT: len += snprintf(out + len, n - len, "%s=%g\n", f->key, *(const float *)(base + f->off)); break;
        case FT_COLOR: len += snprintf(out + len, n - len, "%s=#%06X\n", f->key, *(const unsigned *)(base + f->off) & 0xFFFFFF); break;
        default: len += snprintf(out + len, n - len, "%s=%s\n", f->key, base + f->off); break;
        }
    }
    len += snprintf(out + len, n - len, "prog=");
    for (j = 0; j < 4; j++)
        for (k = 0; k < 4; k++) len += snprintf(out + len, n - len, "%d%s", d->prog[j][k], k < 3 ? "," : (j < 3 ? ";" : "\n"));
}

int engine_def_from_text(const char *txt, MoodDef *d)
{
    const char *p = txt;
    int seen = 0, i;
    char *base = (char *)d;
    *d = MOODS[0];
    while (*p) {
        char line[256], *eq, *val;
        int l = 0;
        while (*p && *p != '\n' && l < 255) { if (*p != '\r') line[l++] = *p; p++; }
        line[l] = 0;
        if (*p == '\n') p++;
        eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        val = eq + 1;
        if (!strcmp(line, "prog")) {
            int j = 0, k = 0, v;
            char *q = val;
            while (*q && j < 4) {
                v = atoi(q);
                d->prog[j][k] = (signed char)(v < 0 ? 0 : v > 13 ? 13 : v);
                while (*q && *q != ',' && *q != ';') q++;
                if (*q == ';') { j++; k = 0; } else k++;
                if (k > 3) { k = 3; }
                if (*q) q++;
            }
            continue;
        }
        for (i = 0; i < (int)(sizeof(DEF_FIELDS) / sizeof(DEF_FIELDS[0])); i++) {
            const DefField *f = &DEF_FIELDS[i];
            if (strcmp(f->key, line)) continue;
            switch (f->type) {
            case FT_INT: *(int *)(base + f->off) = atoi(val); break;
            case FT_FLOAT: *(float *)(base + f->off) = (float)atof(val); break;
            case FT_COLOR: { unsigned c = 0; sscanf(val[0] == '#' ? val + 1 : val, "%x", &c); *(unsigned *)(base + f->off) = c; break; }
            case FT_NAME: snprintf(base + f->off, 48, "%s", val); break;
            case FT_DESC: snprintf(base + f->off, 96, "%s", val); break;
            }
            seen++;
            break;
        }
    }
    /* keep values in ranges the engine understands */
    sanitize_def(d);
    return seen >= 3;
}
const char *engine_category_name(int c) { return (c >= 0 && c < CATEGORY_COUNT) ? CAT_NAMES[c] : ""; }
const char *engine_key_name(int pc) { return KEY_NAMES[((pc % 12) + 12) % 12]; }

static inline float chime_tick(Engine *e)
{
    int j;
    float out = 0.0f, sr = (float)e->sr;
    for (j = 0; j < 3; j++) {
        if (!e->ch_on[j]) continue;
        if (e->ch_delay[j] > 0) { e->ch_delay[j]--; if (e->ch_delay[j] == 0) e->ch_env[j] = 1.0f; continue; }
        e->ch_ph[j] = wrap1(e->ch_ph[j] + e->ch_freq[j] / sr);
        out += (sinf(TWO_PI_F * e->ch_ph[j]) + 0.25f * sinf(2 * TWO_PI_F * e->ch_ph[j]) * e->ch_env[j]) * e->ch_env[j] * 0.12f;
        e->ch_env[j] *= 0.99993f;
        if (e->ch_env[j] < 1e-3f) e->ch_on[j] = 0;
    }
    return out;
}
static int chime_active(Engine *e) { return e->ch_on[0] || e->ch_on[1] || e->ch_on[2]; }

static void release_all(Engine *e)
{
    int i;
    for (i = 0; i < MAXV; i++) {
        Voice *v = &e->v[i];
        if (!v->active) continue;
        if (v->delay > 0) { v->active = 0; continue; }
        v->stage = 2;
    }
}

static void handle_requests(Engine *e)
{
    int parts = e->req_parts, songs = e->req_songs;
    unsigned wr = __atomic_load_n(&e->rq_w, __ATOMIC_ACQUIRE);

    e->energy = e->req_energy;
    e->tempo_mul = e->req_tempo;
    e->locked = e->req_lock;

    if (parts != e->parts) {   /* release the voices of parts that were switched off */
        int i, off = e->parts & ~parts;
        for (i = 0; i < MAXV; i++)
            if (e->v[i].active && (e->v[i].part & off) && e->v[i].part != 0) {
                if (e->v[i].delay > 0) e->v[i].active = 0; else e->v[i].stage = 2;
            }
        e->parts = parts;
    }
    if (songs != e->songs) {
        e->songs = songs;
        if (songs) { e->sbar = 0; e->song_bars = calc_song_bars(e); }
        else if (e->in_gap) { e->in_gap = 0; e->next_step_at = e->pos; }
    }

    if (e->rq_r == wr) return;
    if (!def_trylock()) return;   /* the UI is editing the custom-mood list right now: handle these next block */
    while (e->rq_r != wr) {
        Req *q = &e->rq[e->rq_r % RQ_N];
        int kind = q->kind, rm = q->mood, rb = q->blend, rb2 = q->blend2;
        int rk = q->key, rbpm = q->bpm, rp = q->prog;
        int old_base = e->base;
        __atomic_store_n(&e->rq_r, e->rq_r + 1, __ATOMIC_RELEASE);   /* the slot may be reused now */
        switch (kind) {
        case RQ_MOOD:
            e->mood = rm; e->blend = -1; e->blend2 = -1;
            e->pend_key = e->pend_bpm = e->pend_prog = -1;
            build_mix(e);
            if (!e->silent) { release_all(e); composer_reset(e, 0.6, -1, -1, -1); }
            break;
        case RQ_BLEND:
            e->blend = rb; e->blend2 = rb2;
            build_mix(e);
            if (!e->silent && e->base != old_base) { release_all(e); composer_reset(e, 0.6, -1, -1, -1); }
            else if (!e->silent) update_layers(e);
            break;
        case RQ_NEXT:
            if (!e->silent) {
                release_all(e);
                composer_reset(e, 0.4, -1, -1, -1);
                if (e->songs) e->song_num++;
            }
            break;
        case RQ_REFRESH:   /* a definition changed (mood editor): rebuild the mix, keep playing */
            if (!engine_mood_valid(e->mood)) e->mood = 0;
            if (!engine_mood_valid(e->blend)) e->blend = -1;
            if (!engine_mood_valid(e->blend2)) e->blend2 = -1;
            {
                int old_steps = e->spb, old_scale = e->m->scale;
                build_mix(e);
                if (!e->silent && (e->base != old_base || e->spb != old_steps || e->m->scale != old_scale)) {
                    release_all(e);
                    composer_reset(e, 0.3, -1, -1, -1);
                } else if (!e->silent) {
                    if (e->bpm < e->m->bpm_lo || e->bpm > e->m->bpm_hi) e->bpm = e->m->bpm_lo + rndi(e, e->m->bpm_hi - e->m->bpm_lo + 1);
                    update_layers(e);
                }
            }
            break;
        case RQ_CHIME: {
            static const float NOTES[3][3] = {{72, 76, 79}, {79, 76, 72}, {72, 79, 84}};
            int k = rm < 0 || rm > 2 ? 0 : rm, j;
            for (j = 0; j < 3; j++) { e->ch_freq[j] = mtof(NOTES[k][j]); e->ch_delay[j] = (int)(j * 0.16f * e->sr); e->ch_env[j] = 0; e->ch_ph[j] = 0; e->ch_on[j] = 1; }
            break;
        }
        case RQ_VIBE:
            e->mood = rm; e->blend = rb; e->blend2 = rb2;
            build_mix(e);
            if (!e->silent) { release_all(e); composer_reset(e, 0.5, rk, rbpm, rp); }
            else { e->pend_key = rk; e->pend_bpm = rbpm; e->pend_prog = rp; }
            break;
        }
    }
    def_unlock();
}

void engine_render(Engine *e, float *out, int frames)
{
    int i, k, req_playing;
    float sr = (float)e->sr;
    float fade_coef = 1.0f - expf(-1.0f / (0.35f * sr));
    float vol_target;
    float lvl_acc = 0.0f;

    /* one consistent snapshot of the UI's settings for this block */
    e->req_playing = ld_i(&e->sh_playing); e->req_parts = ld_i(&e->sh_parts);
    e->req_lock = ld_i(&e->sh_lock); e->req_songs = ld_i(&e->sh_songs);
    e->req_volume = ld_f(&e->sh_volume); e->req_ambience = ld_f(&e->sh_ambience);
    e->req_energy = ld_f(&e->sh_energy); e->req_tempo = ld_f(&e->sh_tempo);
    e->req_day_bright = ld_f(&e->sh_day_bright); e->req_day_energy = ld_f(&e->sh_day_energy);
    e->req_day_tempo = ld_f(&e->sh_day_tempo);
    req_playing = e->req_playing;
    vol_target = e->req_volume * e->req_volume;

    handle_requests(e);
    e->amb_target = e->req_ambience * 2.0f;

    if (req_playing && e->silent && !def_trylock()) req_playing = 0;   /* start next block if the UI holds the mood list */
    else if (req_playing && e->silent) {
        e->silent = 0;
        e->playing = 1;
        e->fade = 0.0f;
        fx_clear(e);
        build_mix(e);
        def_unlock();
        composer_reset(e, 0.05, e->pend_key, e->pend_bpm, e->pend_prog);
        e->pend_key = e->pend_bpm = e->pend_prog = -1;
        e->song_num = 1;
        e->dl_time = e->dl_target;
    }
    e->playing = req_playing;

    /* info for the UI */
    st_i(&e->i_mood, e->mood);
    st_i(&e->i_blend, e->blend);
    st_i(&e->i_blend2, e->blend2);
    st_i(&e->i_bpm, (int)(e->bpm * e->tempo_mul * e->req_day_tempo + 0.5f));
    st_i(&e->i_base_bpm, e->bpm);
    st_i(&e->i_key, e->key_root);
    st_i(&e->i_prog, e->prog_idx);
    st_i(&e->i_minor, e->m->scale == 1 || e->m->scale == 2 || e->m->scale == 3);
    st_i(&e->i_playing, req_playing);
    st_i(&e->i_music, mood_is_music(e->m));
    st_i(&e->i_amb, mood_tex_sum(e->m) > 0.0f);
    st_i(&e->i_song, e->song_num);
    st_i(&e->i_gap, e->in_gap);
    st_f(&e->i_spos, (float)((e->sbar * e->spb + e->step) * e->step_len / e->sr));
    st_f(&e->i_slen, (float)(e->song_bars * e->spb * e->step_len / e->sr));

    if (e->silent) {
        memset(out, 0, sizeof(float) * 2 * frames);
        if (chime_active(e)) {
            float v = e->req_volume * e->req_volume * 2.0f;
            for (i = 0; i < frames; i++) { float c = chime_tick(e) * v; out[2 * i] = c; out[2 * i + 1] = c; }
        }
        e->level *= 0.5f;
        st_f(&e->i_level, e->level);
        return;
    }

    {
        float cut_target = e->m->master_cut * (0.8f + 0.4f * eff_energy(e)) * e->req_day_bright;
        e->mcut_s += (cut_target - e->mcut_s) * 0.2f;
        e->mlpc = svf_make(e->mcut_s, sr, 1.1f);
        e->dl_target = (float)(e->step_len * 3.0);
        if (e->dl_target > e->dl_len - 4) e->dl_target = (float)(e->dl_len - 4);
    }

    for (i = 0; i < frames; i++) {
        float L = 0, R = 0, rv = 0, dly = 0, dL, dR, rL, rR, x;
        const Mood *m = e->m;

        while (e->pos >= e->next_step_at) composer_step(e);
        e->pos += 1.0;

        e->wow_ph = wrap1(e->wow_ph + 0.55f / sr);
        e->wow_mul = 1.0f + m->wow * sinf(TWO_PI_F * e->wow_ph);

        for (k = 0; k < MAXV; k++) {
            Voice *v = &e->v[k];
            float s;
            if (!v->active) continue;
            s = voice_tick(e, v);
            L += s * v->gl;
            R += s * v->gr;
            rv += s * REV_SEND[v->inst];
            switch (v->inst) {
            case I_KEYS: case I_PIANO: case I_GUITAR: dly += s * m->dly_keys; break;
            case I_BELL:     dly += s * 0.40f; break;
            case I_PLUCK:    dly += s * 0.28f; break;
            case I_LEAD:     dly += s * 0.30f; break;
            case I_FLUTE: case I_DIZI: dly += s * 0.30f; break;
            case I_KOTO:     dly += s * 0.25f; break;
            case I_SQUARE:   dly += s * 0.15f; break;
            case I_HARP:     dly += s * 0.20f; break;
            case I_MUSICBOX: dly += s * 0.35f; break;
            case I_SITAR:    dly += s * 0.25f; break;
            case I_HORN:     dly += s * 0.15f; break;
            }
        }

        /* ping-pong delay */
        e->dl_time += (e->dl_target - e->dl_time) * 0.00005f;
        dL = delay_read(e, 0);
        dR = delay_read(e, 1);
        e->dl[0][e->dl_wpos] = dly + svf_run(&e->dl_lp[1], &e->dl_lpc, dR, 0) * m->dly_fb;
        e->dl[1][e->dl_wpos] = svf_run(&e->dl_lp[0], &e->dl_lpc, dL, 0) * m->dly_fb;
        if (++e->dl_wpos >= e->dl_len) e->dl_wpos = 0;

        /* reverb */
        rv = (rv + 0.3f * (dL + dR) + e->tex_rev * e->amb_s * 0.8f) * 0.015f;
        e->tex_rev = 0.0f;
        rL = reverb_ch(e, 0, rv);
        rR = reverb_ch(e, 1, rv);

        L += dL * 0.7f + rL * m->rev_mix * 3.0f;
        R += dR * 0.7f + rR * m->rev_mix * 3.0f;

        /* background sounds (scaled by the Sounds slider) */
        e->amb_s += (e->amb_target - e->amb_s) * 0.0005f;
        textures(e, &L, &R);

        /* master: tone, DC block, fades, soft clip */
        L = svf_run(&e->mlp[0], &e->mlpc, L, 0);
        R = svf_run(&e->mlp[1], &e->mlpc, R, 0);
        x = L - e->dc_x[0] + 0.9995f * e->dc_y[0]; e->dc_x[0] = L; e->dc_y[0] = x; L = x;
        x = R - e->dc_x[1] + 0.9995f * e->dc_y[1]; e->dc_x[1] = R; e->dc_y[1] = x; R = x;

        e->fade += ((e->playing ? 1.0f : 0.0f) - e->fade) * fade_coef;
        e->vol_s += (vol_target - e->vol_s) * 0.0005f;
        e->gain_s += (m->gain - e->gain_s) * 0.00005f;
        L *= e->fade * e->vol_s * 2.6f * e->gain_s;
        R *= e->fade * e->vol_s * 2.6f * e->gain_s;
        if (chime_active(e)) { float c = chime_tick(e) * e->vol_s * 2.0f; L += c; R += c; }
        L = tanhf(L);
        R = tanhf(R);
        out[2 * i] = L;
        out[2 * i + 1] = R;
        {
            int w = e->scope_w;   /* only this thread writes scope_w */
            st_f(&e->scope[2 * w], L);
            st_f(&e->scope[2 * w + 1], R);
            __atomic_store_n(&e->scope_w, (w + 1) & (SCOPE_N - 1), __ATOMIC_RELEASE);
        }
        lvl_acc += L * L + R * R;
    }

    e->level = e->level * 0.8f + 0.2f * sqrtf(lvl_acc / (2.0f * frames));
    st_f(&e->i_level, e->level);

    if (!e->playing && e->fade < 1e-4f) {
        for (k = 0; k < MAXV; k++) e->v[k].active = 0;
        e->silent = 1;
    }
}
