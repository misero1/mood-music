/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* ui_viz.c - visualizer mode: 21 effects driven by the live audio and the notes being played.
 * Every effect is a function of (rectangle, time, analysis), so the gallery can draw them all live.
 */
#include "ui_internal.h"

#define FFT_N 1024
#define SRATE 44100.0f
#define PI2 6.2831853f

static const char *EFFECTS[NEFFECTS] = {
    "Spectrum", "Radial", "Oscilloscope", "Mirror Wave", "Particles", "Starfield", "Tunnel", "Ripples", "Aurora",
    "Note Rain", "Stereo Scope", "Peaks", "Bubbles", "Kaleidoscope", "LED Meter", "Orbits", "Fireflies", "Spiral",
    "Sun Pulse", "Lava Lamp", "Retro Grid"};
const char *viz_effect_name(int i) { return EFFECTS[(i % NEFFECTS + NEFFECTS) % NEFFECTS]; }

enum { VB_PREV, VB_NEXT, VB_PLAY, VB_SKIP, VB_GALLERY, VB_FULL, VB_EXIT, VB_COLOR, VB_GALLERY_CLOSE };

/* ------------------------------------------------------------------ */
/* helpers                                                             */
/* ------------------------------------------------------------------ */
static float hsh(int i)
{
    unsigned x = (unsigned)i * 2654435761u + 0x9E3779B9u;
    x ^= x >> 13; x *= 0x5bd1e995u; x ^= x >> 15;
    return (x & 0xFFFFFF) / 16777216.0f;
}
static float g_lod = 1;   /* level of detail: 1 full screen, lower for gallery thumbnails */
static float frac(float x) { return x - floorf(x); }
static float T(void) { return (float)(U->now / 1000.0); }
static float band(float t) /* t 0..1 across the spectrum, interpolated */
{
    float f = clampf(t, 0, 1) * 63;
    int i = (int)f;
    if (i >= 63) return U->vz_bands[63];
    return U->vz_bands[i] + (U->vz_bands[i + 1] - U->vz_bands[i]) * (f - i);
}

static uint32_t base_color(float t)
{
    switch (U->viz_color_mode) {
    case 1: {
        uint32_t a = engine_mood_color(U->mood);
        if (U->blend >= 0) {
            uint32_t b = engine_mood_color(U->blend);
            if (U->blend2 >= 0) {
                uint32_t c = engine_mood_color(U->blend2);
                return t < 0.5f ? mix(a, b, t * 2) : mix(b, c, t * 2 - 1);
            }
            return mix(a, b, t);
        }
        return a;
    }
    case 3: return U->viz_color;
    default: return U->th.per_mood ? engine_mood_color(U->mood) : U->th.accent;
    }
}
/* colour for position t (0..1) in the current colour mode, always bright enough for a dark backdrop */
static uint32_t vc(float t)
{
    float h, s, v;
    uint32_t c;
    if (U->viz_color_mode == 2) { hsv_to_rgb(t * 0.8f + U->vz_flow * 0.02f, 0.72f, 1.0f, &c); return c; }
    rgb_to_hsv(base_color(t), &h, &s, &v);
    h += (t - 0.5f) * 0.16f;
    s = s < 0.05f ? s : clampf(s * 0.9f + 0.1f, 0, 0.95f);
    v = clampf(v < 0.85f ? 0.85f : v, 0, 1);
    hsv_to_rgb(h, s, v, &c);
    return c;
}
static uint32_t bgcol(void) { return mix(U->th.bg, 0x05060A, lum(U->th.bg) < 0.3f ? 0.55f : 0.9f); }

static float g_pts[2 * 1100];
static void vpoly(const float *xy, int n, float lw, uint32_t c)
{
    int i;
    if (n > 1100) n = 1100;
    for (i = 0; i < 2 * n; i++) g_pts[i] = SC(xy[i]);
    cv_polyline(U->c, g_pts, n, SC(lw), c);
}
static void vfill(const float *xy, int n, uint32_t c)
{
    int i;
    if (n > 1100) n = 1100;
    for (i = 0; i < 2 * n; i++) g_pts[i] = SC(xy[i]);
    cv_fill_poly(U->c, g_pts, n, c);
}
static void glow(float x, float y, float r, uint32_t c, float a)
{
    u_circle(x, y, r * 2.4f, A(c, (int)(22 * a)));
    u_circle(x, y, r * 1.5f, A(c, (int)(55 * a)));
    u_circle(x, y, r, A(c, (int)(235 * a)));
}

/* ------------------------------------------------------------------ */
/* analysis                                                            */
/* ------------------------------------------------------------------ */
static void fft(float *re, float *im, int n)
{
    int i, j, k, len;
    for (i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (len = 2; len <= n; len <<= 1) {
        float ang = -PI2 / len, wr = cosf(ang), wi = sinf(ang);
        for (i = 0; i < n; i += len) {
            float cr = 1, ci = 0;
            for (k = 0; k < len / 2; k++) {
                float ur = re[i + k], ui = im[i + k];
                float vr = re[i + k + len / 2] * cr - im[i + k + len / 2] * ci;
                float vi = re[i + k + len / 2] * ci + im[i + k + len / 2] * cr;
                float t;
                re[i + k] = ur + vr; im[i + k] = ui + vi;
                re[i + k + len / 2] = ur - vr; im[i + k + len / 2] = ui - vi;
                t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t;
            }
        }
    }
}

void viz_tick(void)
{
    static float lr[2 * FFT_N], re[FFT_N], im[FFT_N], win[FFT_N];
    static int win_ok;
    float dt, mx = -200, db[64], rms = 0, bass = 0, mid = 0, high = 0, sum = 0;
    int i, b, start = 0;
    NoteEvent ev[64];
    int nev;

    dt = (float)((U->now - U->vz_last) / 1000.0);
    if (dt <= 0 || dt > 0.2f) dt = 1 / 60.0f;
    U->vz_last = U->now;
    if (!win_ok) { for (i = 0; i < FFT_N; i++) win[i] = 0.5f - 0.5f * cosf(PI2 * i / (FFT_N - 1)); win_ok = 1; }

    engine_scope(U->eng, lr, FFT_N);
    for (i = 0; i < FFT_N; i++) {
        float m = 0.5f * (lr[2 * i] + lr[2 * i + 1]);
        re[i] = m * win[i];
        im[i] = 0;
        rms += m * m;
    }
    rms = sqrtf(rms / FFT_N);
    U->vz_rms = U->vz_rms * 0.95f + rms * 0.05f;
    fft(re, im, FFT_N);
    for (b = 0; b < 64; b++) {
        float f0 = 45.0f * powf(14000.0f / 45.0f, b / 64.0f), f1 = 45.0f * powf(14000.0f / 45.0f, (b + 1) / 64.0f);
        int k0 = (int)(f0 * FFT_N / SRATE), k1 = (int)(f1 * FFT_N / SRATE);
        float m = 0;
        if (k1 <= k0) k1 = k0 + 1;
        for (i = k0; i < k1 && i < FFT_N / 2; i++) { float v = re[i] * re[i] + im[i] * im[i]; if (v > m) m = v; }
        m = sqrtf(m) / (FFT_N / 4.0f);
        db[b] = 20 * log10f(m + 1e-9f) + 4.0f * log2f(f0 / 45.0f);   /* tilt: music gets quieter as it goes up */
        if (db[b] > mx) mx = db[b];
    }
    /* automatic gain so the picture doesn't depend on the volume slider */
    if (rms < 1e-5f) mx = U->vz_ref;
    if (mx > U->vz_ref) U->vz_ref += (mx - U->vz_ref) * 0.3f;
    else U->vz_ref += (mx - U->vz_ref) * 0.004f;
    if (U->vz_ref < -60) U->vz_ref = -60;
    for (b = 0; b < 64; b++) {
        float v = rms < 1e-5f ? 0 : clampf((db[b] - U->vz_ref + 46 + (U->viz_sens - 0.5f) * 26) / 46.0f, 0, 1);
        v = v * v;
        if (v > U->vz_bands[b]) U->vz_bands[b] += (v - U->vz_bands[b]) * 0.65f;
        else U->vz_bands[b] += (v - U->vz_bands[b]) * clampf(dt * 9, 0, 1);
        if (U->vz_bands[b] > U->vz_peaks[b]) U->vz_peaks[b] = U->vz_bands[b];
        else U->vz_peaks[b] -= dt * 0.45f;
        if (U->vz_peaks[b] < 0) U->vz_peaks[b] = 0;
        if (b < 10) bass += U->vz_bands[b];
        else if (b < 38) mid += U->vz_bands[b];
        else high += U->vz_bands[b];
        sum += U->vz_bands[b];
    }
    U->vz_bass = bass / 10; U->vz_mid = mid / 28; U->vz_high = high / 26; U->vz_energy = sum / 64;

    /* beats */
    U->vz_beat *= expf(-dt * 5.0f);
    if (U->vz_bass > U->vz_avg_bass * 1.22f + 0.05f && U->now - U->vz_beats[(U->vz_beat_n + 15) % 16] > 260 && U->playing) {
        U->vz_beat = 1;
        U->vz_beats[U->vz_beat_n % 16] = U->now;
        U->vz_beat_n++;
    }
    U->vz_avg_bass += (U->vz_bass - U->vz_avg_bass) * clampf(dt * 2.5f, 0, 1);

    /* waveform: trigger on an upward zero crossing so the oscilloscope stands still */
    for (i = 1; i < FFT_N - 512; i++) {
        float a = lr[2 * (i - 1)] + lr[2 * (i - 1) + 1], c = lr[2 * i] + lr[2 * i + 1];
        if (a < 0 && c >= 0) { start = i; break; }
    }
    {
        float g = 0.32f / (U->vz_rms + 0.015f) * (0.6f + U->viz_sens * 0.8f);
        for (i = 0; i < 512; i++) {
            int k = start + i;
            U->vz_l[i] = clampf(lr[2 * k] * g, -1.2f, 1.2f);
            U->vz_r[i] = clampf(lr[2 * k + 1] * g, -1.2f, 1.2f);
            U->vz_wave[i] = 0.5f * (U->vz_l[i] + U->vz_r[i]);
        }
    }
    /* history for the Peaks effect */
    {
        static double last_hist;
        if (U->now - last_hist > 70) {
            last_hist = U->now;
            U->vz_hist_pos = (U->vz_hist_pos + 1) % 32;
            memcpy(U->vz_hist[U->vz_hist_pos], U->vz_bands, sizeof(U->vz_bands));
        }
    }
    /* notes */
    for (i = 0; i < U->vz_nn; i++) U->vz_notes[i].t += dt;
    nev = engine_note_events(U->eng, &U->vz_note_seq, ev, 64);
    for (i = 0; i < nev; i++) {
        int slot = -1, k;
        float oldest = -1;
        if (ev[i].inst == I_KICK || ev[i].inst == I_SNARE || ev[i].inst == I_HAT || ev[i].inst == I_CRASH) continue;
        if (U->vz_nn < 160) slot = U->vz_nn++;
        else for (k = 0; k < 160; k++) if (U->vz_notes[k].t > oldest) { oldest = U->vz_notes[k].t; slot = k; }
        U->vz_notes[slot].midi = ev[i].midi;
        U->vz_notes[slot].t = -ev[i].delay;
        U->vz_notes[slot].size = clampf(ev[i].vel, 0.2f, 1);
        U->vz_notes[slot].x = clampf((ev[i].midi - 28) / 72.0f, 0, 1);
        U->vz_notes[slot].hue = hsh(ev[i].midi * 7 + (int)U->vz_note_seq);
        U->vz_notes[slot].y = (float)ev[i].part;
    }
    U->vz_flow += dt * (0.35f + U->vz_energy * 1.4f + U->vz_beat * 0.4f) * (U->playing ? 1 : 0.15f);

    if (U->viz_auto && !U->viz_gallery && U->now >= U->viz_cycle_at) {
        U->viz_effect = (U->viz_effect + 1) % NEFFECTS;
        U->viz_cycle_at = U->now + 30000;
    }
}

/* ------------------------------------------------------------------ */
/* effects                                                             */
/* ------------------------------------------------------------------ */
static void fx_spectrum(float x, float y, float w, float h)
{
    int n = w > 700 ? 64 : 40, i;
    float bw = w / n, base = y + h * 0.78f;
    for (i = 0; i < n; i++) {
        float t = (float)i / (n - 1), v = band(t), bh = 2 + v * h * 0.68f, bx = x + i * bw + bw * 0.14f;
        uint32_t c = vc(t);
        float pk = U->vz_peaks[(int)(t * 63)];
        u_rrect(bx, base - bh, bw * 0.72f, bh, bw * 0.2f, A(c, 235));
        u_rrect(bx, base + 3, bw * 0.72f, bh * 0.35f, bw * 0.2f, A(c, 40));
        u_rect(bx, base - 4 - pk * h * 0.68f, bw * 0.72f, 3, A(mix(c, 0xFFFFFF, 0.5f), 220));
    }
}

static void fx_radial(float x, float y, float w, float h)
{
    float cx = x + w / 2, cy = y + h / 2, m = fminf(w, h), r0 = m * 0.17f * (1 + U->vz_beat * 0.1f + U->vz_bass * 0.1f);
    int i, n = 96;
    u_circle(cx, cy, r0 * 0.92f, A(vc(0.1f), (int)(30 + 50 * U->vz_bass)));
    u_ring(cx, cy, r0 * 0.92f, 2, A(vc(0.2f), 200));
    for (i = 0; i < n; i++) {
        float a = PI2 * i / n + U->vz_flow * 0.15f, t = fabsf((float)i / n * 2 - 1);
        float v = band(1 - t), len = 4 + v * m * 0.3f;
        u_line(cx + cosf(a) * r0, cy + sinf(a) * r0, cx + cosf(a) * (r0 + len), cy + sinf(a) * (r0 + len), fmaxf(2, m * 0.006f), A(vc(1 - t), 235));
    }
}

static void fx_scope(float x, float y, float w, float h)
{
    float pts[2 * 512], mid = y + h / 2, amp = h * 0.33f;
    int i;
    for (i = 0; i < 512; i++) { pts[2 * i] = x + w * i / 511.0f; pts[2 * i + 1] = mid - U->vz_wave[i] * amp; }
    u_rect(x, mid, w, 1, A(0xFFFFFF, 18));
    {
        float half[2 * 256];
        for (i = 0; i < 256; i++) { half[2 * i] = pts[4 * i]; half[2 * i + 1] = pts[4 * i + 1]; }
        vpoly(half, 256, 9, A(vc(0.3f), 40));
        vpoly(half, 256, 4, A(vc(0.5f), 90));
    }
    vpoly(pts, 512, 1.8f, A(mix(vc(0.5f), 0xFFFFFF, 0.4f), 255));
}

static void fx_mirror(float x, float y, float w, float h)
{
    float pk[2 * 132], bd[2 * 132], mid = y + h / 2;
    int i, n = 64, layer;
    for (layer = 0; layer < 2; layer++) {
        float *p = layer ? bd : pk;
        for (i = 0; i < n; i++) {
            float t = (float)i / (n - 1), v = layer ? band(t) : U->vz_peaks[(int)(t * 63)];
            float ws = 0.6f + 0.4f * sinf(t * 9 + U->vz_flow * 2);
            p[2 * i] = x + w * t;
            p[2 * i + 1] = mid - (2 + v * h * 0.42f * ws);
            p[2 * (2 * n - 1 - i)] = x + w * t;
            p[2 * (2 * n - 1 - i) + 1] = mid + (2 + v * h * 0.42f * ws);
        }
        vfill(p, 2 * n, A(vc(layer ? 0.6f : 0.2f), layer ? 200 : 60));
    }
    u_rect(x, mid - 0.5f, w, 1, A(0xFFFFFF, 120));
}

static void fx_particles(float x, float y, float w, float h)
{
    float cx = x + w / 2, cy = y + h / 2, m = fminf(w, h), now = T();
    int b, i;
    /* a burst for each recent beat */
    for (b = 0; b < 16; b++) {
        int idx = U->vz_beat_n - 1 - b;
        float age;
        if (idx < 0) break;
        age = (float)(U->now - U->vz_beats[idx % 16]) / 1000.0f;
        if (age > 1.8f) continue;
        for (i = 0; i < (int)(48 * g_lod); i++) {
            float a = hsh(idx * 97 + i) * PI2, sp = 0.25f + hsh(idx * 31 + i * 7) * 0.6f;
            float d = m * sp * (1 - expf(-age * 2.2f)), al = 1 - age / 1.8f;
            glow(cx + cosf(a) * d, cy + sinf(a) * d, 1.8f + 2.6f * hsh(i + idx), vc(hsh(i * 3 + idx)), al);
        }
    }
    /* a steady swirl fed by the music's energy */
    for (i = 0; i < (int)(160 * g_lod); i++) {
        float life = 3.0f, ph = frac(now / life + hsh(i)), a = hsh(i + 500) * PI2 + ph * 2.2f + U->vz_flow * 0.1f;
        float d = m * 0.06f + ph * m * 0.48f * (0.6f + U->vz_energy);
        u_circle(cx + cosf(a) * d, cy + sinf(a) * d, 1.4f + band(hsh(i + 9)) * 3.5f, A(vc(ph), (int)(255 * (1 - ph) * clampf(0.45f + U->vz_energy, 0, 1))));
    }
    glow(cx, cy, m * 0.03f * (1 + U->vz_beat), vc(0.5f), 0.8f);
}

static void fx_starfield(float x, float y, float w, float h)
{
    float cx = x + w / 2, cy = y + h / 2, maxr = sqrtf(w * w + h * h) / 2;
    int n = (int)clampf(w * h / 2600 * g_lod, 30, 260), i;
    for (i = 0; i < n; i++) {
        float a = hsh(i) * PI2, z = frac(hsh(i + 777) + U->vz_flow * 0.22f), p = z * z * z;
        float r = maxr * p, sz = 0.4f + z * 2.4f * (1 + U->vz_beat * 0.6f);
        uint32_t c = mix(0xFFFFFF, vc(hsh(i + 3)), 0.6f);
        float sx = cx + cosf(a) * r, sy = cy + sinf(a) * r;
        if (z > 0.55f) u_line(sx, sy, cx + cosf(a) * r * 0.93f, cy + sinf(a) * r * 0.93f, sz, A(c, (int)(120 * z)));
        u_circle(sx, sy, sz, A(c, (int)(255 * fminf(1, z * 1.6f))));
    }
}

static void fx_tunnel(float x, float y, float w, float h)
{
    float cx = x + w / 2 + sinf(U->vz_flow * 0.7f) * w * 0.04f, cy = y + h / 2 + cosf(U->vz_flow * 0.5f) * h * 0.04f;
    float maxr = sqrtf(w * w + h * h) * 0.6f, pts[2 * 7];
    int k, j, sides = 6;
    for (k = 0; k < 16; k++) {
        float d = frac(k / 16.0f + U->vz_flow * 0.25f), r = maxr * d * d, rot = U->vz_flow * 0.3f + d * 1.5f;
        float v = band(d);
        for (j = 0; j <= sides; j++) {
            float a = rot + PI2 * j / sides, rr = r * (1 + v * 0.18f);
            pts[2 * j] = cx + cosf(a) * rr;
            pts[2 * j + 1] = cy + sinf(a) * rr;
        }
        vpoly(pts, sides + 1, 1 + d * 5, A(vc(d), (int)(255 * fminf(1, d * 1.8f))));
    }
}

static void fx_ripples(float x, float y, float w, float h)
{
    float m = fminf(w, h);
    int b, i;
    for (b = 0; b < 16; b++) {
        int idx = U->vz_beat_n - 1 - b;
        float age;
        if (idx < 0) break;
        age = (float)(U->now - U->vz_beats[idx % 16]) / 1000.0f;
        if (age > 3) continue;
        for (i = 0; i < (g_lod < 1 ? 1 : 3); i++) {
            float r = (age - i * 0.18f) * m * 0.22f;
            if (r > 0) u_ring(x + w / 2, y + h / 2, r, 2.5f - i * 0.6f, A(vc(age / 3), (int)(200 * (1 - age / 3) * (1 - i * 0.3f))));
        }
    }
    {
        int drawn = 0, cap = (int)(40 * g_lod);
    for (i = 0; i < U->vz_nn && drawn < cap; i++) {
        float age = U->vz_notes[i].t;
        float px, py;
        if (age < 0 || age > 2.2f) continue;
        drawn++;
        px = x + w * (0.08f + 0.84f * U->vz_notes[i].x);
        py = y + h * (0.15f + 0.7f * hsh((int)(U->vz_notes[i].hue * 1e6f)));
        u_ring(px, py, 3 + age * m * 0.09f * U->vz_notes[i].size, 1.6f, A(vc(U->vz_notes[i].x), (int)(220 * (1 - age / 2.2f))));
        if (age < 0.2f) u_circle(px, py, 3, A(0xFFFFFF, (int)(255 * (1 - age / 0.2f))));
    }
    }
}

static void fx_aurora(float x, float y, float w, float h)
{
    int i, k, n = 48;
    float pts[2 * 100];
    for (i = 0; i < 50; i++) {
        float tw = 0.5f + 0.5f * sinf(T() * (1 + hsh(i)) * 2 + i);
        u_circle(x + hsh(i) * w, y + hsh(i + 50) * h * 0.6f, 1 + hsh(i + 9), A(0xFFFFFF, (int)(40 + 120 * tw)));
    }
    for (k = 0; k < 5; k++) {
        float base = y + h * (0.25f + k * 0.08f), th = h * (0.18f + 0.25f * U->vz_energy) * (1 - k * 0.12f);
        for (i = 0; i < n; i++) {
            float t = (float)i / (n - 1), px = x + w * t;
            float py = base + sinf(t * (3 + k) + U->vz_flow * (0.6f + k * 0.15f) + k) * h * 0.07f + sinf(t * 11 + U->vz_flow * 1.3f) * h * 0.02f * band(t);
            pts[2 * i] = px; pts[2 * i + 1] = py;
            pts[2 * (2 * n - 1 - i)] = px;
            pts[2 * (2 * n - 1 - i) + 1] = py + th * (0.5f + band(t) * 0.8f);
        }
        vfill(pts, 2 * n, A(vc(k / 4.0f), 42));
        vpoly(pts, n, 2, A(vc(k / 4.0f), 150));
    }
}

static void fx_noterain(float x, float y, float w, float h)
{
    int i, k;
    float kb = h * 0.1f, ky = y + h - kb, kw = w / 72;
    for (i = 0; i < U->vz_nn; i++) {
        float age = U->vz_notes[i].t, fall = 3.2f;
        float px, py, sz;
        uint32_t c;
        if (age < 0 || age > fall) continue;
        px = x + w * U->vz_notes[i].x;
        py = y + (ky - y) * (age / fall);
        sz = 3 + U->vz_notes[i].size * 6;
        c = vc(U->vz_notes[i].x);
        u_rrect(px - sz / 2, py - sz * 4, sz, sz * 4, sz / 2, A(c, 60));
        glow(px, py, sz * 0.8f, c, 1 - age / fall * 0.5f);
    }
    for (k = 0; k < 72; k++) {
        int pc = (k + 28) % 12, black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        float lit = 0;
        for (i = 0; i < U->vz_nn; i++) {
            if (U->vz_notes[i].midi == k + 28 && U->vz_notes[i].t >= 0 && U->vz_notes[i].t < 0.5f) {
                float v = 1 - U->vz_notes[i].t / 0.5f;
                if (v > lit) lit = v;
            }
        }
        u_rect(x + k * kw + 0.5f, ky + (black ? 0 : 0), kw - 1, black ? kb * 0.62f : kb,
               A(lit > 0 ? mix(black ? 0x202228 : 0xE8EAF0, vc((float)k / 72), lit) : (black ? 0x202228 : 0xC8CAD2), black ? 255 : 200));
    }
}

static void fx_stereo(float x, float y, float w, float h)
{
    float cx = x + w / 2, cy = y + h / 2, k = fminf(w, h) * 0.3f, pts[2 * 512];
    int i;
    u_line(cx - k * 1.3f, cy, cx + k * 1.3f, cy, 1, A(0xFFFFFF, 25));
    u_line(cx, cy - k * 1.3f, cx, cy + k * 1.3f, 1, A(0xFFFFFF, 25));
    u_ring(cx, cy, k * 1.1f, 1, A(0xFFFFFF, 20));
    {
        static float side_gain = 4, mid_gain = 1;
        float ms = 0.02f, mm = 0.02f;
        for (i = 0; i < 512; i++) { ms = fmaxf(ms, fabsf(U->vz_l[i] - U->vz_r[i])); mm = fmaxf(mm, fabsf(U->vz_l[i] + U->vz_r[i])); }
        side_gain += (clampf(0.9f / ms, 1, 12) - side_gain) * 0.08f;   /* near-mono music still fills the scope */
        mid_gain += (clampf(0.9f / mm, 0.3f, 4) - mid_gain) * 0.08f;
        for (i = 0; i < 512; i++) {
            float l = U->vz_l[i], r = U->vz_r[i];
            pts[2 * i] = cx + (l - r) * side_gain * k;
            pts[2 * i + 1] = cy - (l + r) * mid_gain * k;
        }
    }
    vpoly(pts, 512, 5, A(vc(0.3f), 45));
    vpoly(pts, 512, 1.4f, A(mix(vc(0.6f), 0xFFFFFF, 0.3f), 230));
}

static void fx_peaks(float x, float y, float w, float h)
{
    int r, i, n = g_lod < 1 ? 20 : 32, rows = g_lod < 1 ? 9 : 18;
    float pts[2 * 100];
    uint32_t back = bgcol();
    for (r = rows - 1; r >= 0; r--) {
        int hr = r * 31 / (rows - 1);
        float *row = U->vz_hist[(U->vz_hist_pos - hr + 32) % 32], depth = (float)r / (rows - 1);
        float sc = 1 - depth * 0.55f, rw = w * 0.9f * sc, rx = x + (w - rw) / 2, base = y + h * (0.9f - depth * 0.55f);
        for (i = 0; i < n; i++) {
            float t = (float)i / (n - 1), fi = t * 63, v = row[(int)fi];
            pts[2 * i] = rx + rw * t;
            pts[2 * i + 1] = base - v * h * 0.35f * sc;
        }
        pts[2 * n] = rx + rw; pts[2 * n + 1] = base + 2;
        pts[2 * n + 2] = rx; pts[2 * n + 3] = base + 2;
        vfill(pts, n + 2, A(back, 255));
        vpoly(pts, n, 1.5f, A(vc(1 - depth), (int)(255 * (1 - depth * 0.75f))));
    }
}

static void fx_bubbles(float x, float y, float w, float h)
{
    int i, n = (int)clampf(w * h / 9000 * g_lod, 10, 70);
    for (i = 0; i < n; i++) {
        float sp = 0.05f + hsh(i + 3) * 0.12f, ph = frac(hsh(i + 5) + U->vz_flow * sp);
        float r = (4 + hsh(i + 9) * 16) * (1 + band(hsh(i + 11)) * 1.2f) * fminf(1, w / 600);
        float bx = x + hsh(i) * w + sinf(U->vz_flow * 1.5f + i) * 12, by = y + h + r - ph * (h + 2 * r);
        uint32_t c = vc(hsh(i + 11));
        u_circle(bx, by, r, A(c, 30));
        u_ring(bx, by, r, 1.5f, A(c, 200));
        u_circle(bx - r * 0.35f, by - r * 0.35f, r * 0.18f, A(0xFFFFFF, 180));
    }
}

static void fx_kaleido(float x, float y, float w, float h)
{
    float cx = x + w / 2, cy = y + h / 2, maxr = fminf(w, h) * 0.46f, pts[2 * 32];
    int s, k, seg = 12;
    for (s = 0; s < seg; s++) {
        float rot = PI2 * s / seg + U->vz_flow * 0.15f, dir = (s & 1) ? -1.0f : 1.0f;
        for (k = 0; k < 32; k++) {
            float t = k / 31.0f, r = maxr * t, off = ((band(t) - 0.25f) * 0.55f + sinf(U->vz_flow + k * 0.4f) * 0.06f) * dir;
            pts[2 * k] = cx + cosf(rot + off) * r;
            pts[2 * k + 1] = cy + sinf(rot + off) * r;
            if (k % 4 == 3) u_circle(pts[2 * k], pts[2 * k + 1], 1.5f + band(t) * 6, A(vc(t), 200));
        }
        vpoly(pts, 32, 2, A(vc((float)s / seg), 210));
    }
    glow(cx, cy, 6 + U->vz_bass * 14, vc(0.5f), 1);
}

static void fx_led(float x, float y, float w, float h)
{
    int cols = w > 700 ? 32 : 20, rows = 18, c, r;
    float cw = w * 0.9f / cols, rh = h * 0.8f / rows, x0 = x + w * 0.05f, y0 = y + h * 0.9f;
    for (c = 0; c < cols; c++) {
        float t = (float)c / (cols - 1), v = band(t), pk = U->vz_peaks[(int)(t * 63)];
        int lit = (int)(v * rows + 0.5f), pr = (int)(pk * rows);
        for (r = 0; r < rows; r++) {
            float rt = (float)r / (rows - 1);
            uint32_t col = U->viz_color_mode == 2 ? (rt < 0.6f ? 0x3BE37A : rt < 0.85f ? 0xF5D547 : 0xFF4D4D) : vc(rt);
            int on = r < lit || r == pr;
            u_rrect(x0 + c * cw + 1.5f, y0 - (r + 1) * rh + 1.5f, cw - 3, rh - 3, 2, A(col, on ? 240 : 22));
        }
    }
}

static void fx_orbits(float x, float y, float w, float h)
{
    float cx = x + w / 2, cy = y + h / 2, m = fminf(w, h);
    int k;
    glow(cx, cy, m * (0.05f + U->vz_bass * 0.04f + U->vz_beat * 0.015f), vc(0.05f), 1);
    for (k = 0; k < 7; k++) {
        float r = m * (0.12f + k * 0.055f), a = U->vz_flow * (1.4f / (k + 1)) + hsh(k) * PI2, v = band(k / 6.0f);
        uint32_t c = vc(k / 6.0f);
        u_ring(cx, cy, r, 1, A(0xFFFFFF, 22));
        u_arc(cx, cy, r, a - 0.9f, a, 2.5f, A(c, 90));
        glow(cx + cosf(a) * r, cy + sinf(a) * r, 2.5f + v * m * 0.025f, c, 1);
    }
}

static void fx_fireflies(float x, float y, float w, float h)
{
    int i, j, n = (int)(84 * g_lod);
    for (i = 0; i < n; i++) {
        float px = x + w * (0.5f + 0.45f * sinf(U->vz_flow * 0.25f * (0.4f + hsh(i)) + hsh(i + 1) * PI2) * cosf(U->vz_flow * 0.11f * (0.5f + hsh(i + 2)) + i));
        float py = y + h * (0.5f + 0.42f * sinf(U->vz_flow * 0.19f * (0.5f + hsh(i + 3)) + hsh(i + 4) * PI2));
        float br = 0.4f + 0.3f * sinf(T() * (1.5f + hsh(i + 5) * 2) + i);
        for (j = 0; j < U->vz_nn; j++)
            if ((U->vz_notes[j].midi % 12) == (i % 12) && U->vz_notes[j].t >= 0 && U->vz_notes[j].t < 0.7f) {
                float v = 1 - U->vz_notes[j].t / 0.7f;
                if (v > br) br = v;
            }
        glow(px, py, 2.5f + br * 3, vc((i % 12) / 11.0f), clampf(br, 0.3f, 1));
    }
}

static void fx_spiral(float x, float y, float w, float h)
{
    float cx = x + w / 2, cy = y + h / 2, maxr = fminf(w, h) * 0.47f;
    int k, n = (int)(160 * g_lod);
    for (k = 0; k < n; k++) {
        float t = (float)k / n, a = k * 0.38f + U->vz_flow * 0.5f, r = maxr * sqrtf(t), v = band(t);
        u_circle(cx + cosf(a) * r, cy + sinf(a) * r, 1.2f + v * 7, A(vc(t), (int)(90 + 165 * v)));
    }
}

static void fx_sun(float x, float y, float w, float h)
{
    float cx = x + w / 2, cy = y + h / 2, m = fminf(w, h), r = m * 0.14f * (1 + U->vz_bass * 0.45f + U->vz_beat * 0.12f);
    int i, n = 60;
    uint32_t c = vc(0.15f);
    for (i = 8; i >= 1; i--) u_circle(cx, cy, r * (1 + i * 0.22f), A(c, 10 + (8 - i) * 3));
    for (i = 0; i < n; i++) {
        float a = PI2 * i / n + U->vz_flow * 0.08f, v = band(fabsf((float)i / n * 2 - 1)), l = r * (0.35f + v * 1.6f);
        u_line(cx + cosf(a) * r * 1.08f, cy + sinf(a) * r * 1.08f, cx + cosf(a) * (r * 1.08f + l), cy + sinf(a) * (r * 1.08f + l), 2.2f, A(vc(v), 200));
    }
    u_circle(cx, cy, r, A(c, 255));
    u_circle(cx, cy, r * 0.75f, A(mix(c, 0xFFFFFF, 0.4f), 255));
}

static void fx_lava(float x, float y, float w, float h)
{
    float cx = x + w / 2, cy = y + h / 2, m = fminf(w, h);
    int i;
    for (i = 0; i < 9; i++) {
        float bx = cx + sinf(U->vz_flow * 0.22f * (1 + hsh(i)) + i * 2.1f) * w * 0.32f;
        float by = cy + sinf(U->vz_flow * 0.15f * (1 + hsh(i + 2)) + i * 1.7f) * h * 0.34f;
        float r = m * (0.05f + hsh(i + 4) * 0.06f) * (1 + U->vz_bass * 0.45f + band(hsh(i + 6)) * 0.25f);
        uint32_t c = vc(i / 8.0f);
        u_circle(bx, by, r * 1.6f, A(c, 30));
        u_circle(bx, by, r * 1.25f, A(c, 70));
        u_circle(bx, by, r, A(c, 220));
        u_circle(bx - r * 0.3f, by - r * 0.3f, r * 0.35f, A(mix(c, 0xFFFFFF, 0.5f), 120));
    }
}

static void fx_retro(float x, float y, float w, float h)
{
    float hz = y + h * 0.58f, cx = x + w / 2, sr = h * 0.24f * (1 + U->vz_beat * 0.04f), pts[2 * 70];
    int i, n = 64;
    uint32_t sun1 = U->viz_color_mode == 2 ? 0xFFD35C : vc(0.1f), sun2 = U->viz_color_mode == 2 ? 0xFF4FA8 : vc(0.9f), grid = U->viz_color_mode == 2 ? 0xFF4FD8 : vc(0.75f);
    for (i = 0; i < 24; i++) {   /* sun with stripes */
        float yy = hz - sr + i * (sr / 24) * 1.0f, t = i / 23.0f, dy = yy - (hz - sr * 0.15f), half;
        float rr = sr * sr - (yy - hz + sr * 0.15f) * (yy - hz + sr * 0.15f);
        (void)dy;
        if (rr <= 0) continue;
        half = sqrtf(rr);
        if (t > 0.5f && (i % 3) == 0) continue;
        u_rect(cx - half, yy, half * 2, sr / 24 + 0.6f, A(mix(sun1, sun2, t), 255));
    }
    for (i = 0; i < n; i++) {   /* mountains from the spectrum */
        float t = (float)i / (n - 1), d = fabsf(t - 0.5f) * 2;
        pts[2 * i] = x + w * t;
        pts[2 * i + 1] = hz - (h * 0.04f + band(d) * h * 0.22f) * (0.3f + d);
    }
    pts[2 * n] = x + w; pts[2 * n + 1] = hz; pts[2 * n + 2] = x; pts[2 * n + 3] = hz;
    vfill(pts, n + 2, A(mix(bgcol(), grid, 0.12f), 255));
    vpoly(pts, n, 2, A(grid, 230));
    u_rect(x, hz, w, y + h - hz, A(mix(bgcol(), grid, 0.05f), 255));
    for (i = 0; i < 14; i++) {   /* moving horizontal lines */
        float z = frac(i / 14.0f + U->vz_flow * 0.35f), yy = hz + (y + h - hz) * z * z;
        u_rect(x, yy, w, 1 + z * 2, A(grid, (int)(60 + 195 * z)));
    }
    for (i = -12; i <= 12; i++) u_line(cx + i * w * 0.012f, hz, cx + i * w * 0.16f, y + h, 1.5f, A(grid, 170));
    u_rect(x, hz, w, 2, A(grid, 255));
}

static void draw_effect(int e, float x, float y, float w, float h)
{
    switch (e) {
    case 0: fx_spectrum(x, y, w, h); break;
    case 1: fx_radial(x, y, w, h); break;
    case 2: fx_scope(x, y, w, h); break;
    case 3: fx_mirror(x, y, w, h); break;
    case 4: fx_particles(x, y, w, h); break;
    case 5: fx_starfield(x, y, w, h); break;
    case 6: fx_tunnel(x, y, w, h); break;
    case 7: fx_ripples(x, y, w, h); break;
    case 8: fx_aurora(x, y, w, h); break;
    case 9: fx_noterain(x, y, w, h); break;
    case 10: fx_stereo(x, y, w, h); break;
    case 11: fx_peaks(x, y, w, h); break;
    case 12: fx_bubbles(x, y, w, h); break;
    case 13: fx_kaleido(x, y, w, h); break;
    case 14: fx_led(x, y, w, h); break;
    case 15: fx_orbits(x, y, w, h); break;
    case 16: fx_fireflies(x, y, w, h); break;
    case 17: fx_spiral(x, y, w, h); break;
    case 18: fx_sun(x, y, w, h); break;
    case 19: fx_lava(x, y, w, h); break;
    default: fx_retro(x, y, w, h); break;
    }
}

/* ------------------------------------------------------------------ */
/* screen                                                              */
/* ------------------------------------------------------------------ */
static void paint_gallery(void)
{
    float M = 28, top = 76, gap = 14, tw = 0, th = 0, avail_h = U->H - top - 20;
    int cols, rows, i;
    for (cols = 3; cols <= 7; cols++) {
        tw = (U->W - 2 * M - (cols - 1) * gap) / cols;
        th = tw * 0.58f + 26;
        rows = (NEFFECTS + cols - 1) / cols;
        if (rows * (th + gap) - gap <= avail_h) break;
    }
    if (cols > 7) cols = 7;
    u_rect(0, 0, U->W, U->H, A(0x05060A, 238));
    u_zone(0, 0, U->W, U->H, Z_BLOCK, 0, CUR_ARROW);
    u_text("Choose an effect", M, 18, 400, 40, 22, 1, 0xFFFFFF, CV_LEFT | CV_VCENTER);
    button(U->W - M - 110, 20, 110, 38, ICN_CLOSE, "Close", 0, 1, u_hot(Z_VIZ_BTN, VB_GALLERY_CLOSE), Z_VIZ_BTN, VB_GALLERY_CLOSE);
    for (i = 0; i < NEFFECTS; i++) {
        float x = M + (i % cols) * (tw + gap), y = top + (i / cols) * (th + gap), ph = th - 26;
        int sel = i == U->viz_effect, hv = u_hot(Z_VIZ_EFFECT, i);
        u_rrect(x, y, tw, ph, 10, A(bgcol(), 255));
        u_clip(x, y, tw, ph);
        g_lod = 0.4f;
        draw_effect(i, x, y, tw, ph);
        g_lod = 1;
        u_unclip();
        u_srect(x, y, tw, ph, 10, sel ? 2.5f : 1, A(sel ? P.accent : hv ? 0xFFFFFF : 0x3A3D46, 255));
        u_text(EFFECTS[i], x, y + ph + 2, tw, 24, 13, sel, sel ? 0xFFFFFF : 0xB8BCC6, CV_CENTER | CV_VCENTER | CV_ELLIPSIS);
        u_zone(x, y, tw, th, Z_VIZ_EFFECT, i, CUR_HAND);
    }
}

void viz_paint(void)
{
    float since = (float)(U->now - U->last_input), a;
    int show;
    /* the visualizer always uses a dark palette for its controls */
    P.surf = 0x1C1E25; P.hover = 0x2A2D36; P.text = 0xF1F3F6; P.text2 = 0xA8ADB8; P.dim = 0x5E636E; P.line = 0x30333C;
    P.track = 0x34373F; P.drawer = 0x17191F; P.dark = 1;
    if (lum(P.accent) < 0.25f) { P.accent = mix(P.accent, 0xFFFFFF, 0.4f); P.on_acc = on_color(P.accent); }

    cv_gradient_rect(U->c, 0, 0, SC(U->W), SC(U->H), A(bgcol(), 255), A(mix(bgcol(), vc(0.5f), 0.08f + U->vz_bass * 0.06f), 255), 0);
    draw_effect(U->viz_effect, 0, 0, U->W, U->H);
    u_zone(0, 0, U->W, U->H, Z_VIZ_AREA, 0, CUR_ARROW);

    show = since < 2600 || !U->playing || U->viz_gallery || U->picker >= 0 || U->drag_id;
    a = show ? 1 : clampf(1 - (since - 2600) / 500.0f, 0, 1);
    U->vz_ctl_a = a;

    if (U->viz_info || a > 0.01f) {   /* now playing */
        char title[200], detail[120];
        EngineInfo in;
        int al = U->viz_info ? 255 : (int)(255 * a);
        engine_get_info(U->eng, &in);
        mix_title(U->mood, U->blend, U->blend2, title, sizeof(title));
        if (!U->playing) snprintf(detail, sizeof(detail), "Paused");
        else if (in.is_music) snprintf(detail, sizeof(detail), "%s %s \xc2\xb7 %d BPM \xc2\xb7 %s", engine_key_name(in.key_pc), in.minor ? "minor" : "major", in.bpm, EFFECTS[U->viz_effect]);
        else snprintf(detail, sizeof(detail), "Background sounds \xc2\xb7 %s", EFFECTS[U->viz_effect]);
        u_text(title, 28, 18, U->W * 0.6f, 30, 19, 1, A(0xFFFFFF, al), CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
        u_text(detail, 28, 46, U->W * 0.6f, 22, 13, 0, A(0xC8CCD4, al), CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
        if (U->tm_running) {
            char t[16], lab[48];
            timer_format(t, sizeof(t));
            snprintf(lab, sizeof(lab), "%s %s", timer_phase_name(U->tm_phase), t);
            u_text(lab, 28, 68, 300, 22, 13, 1, A(timer_color(U->tm_phase), al), CV_LEFT | CV_VCENTER);
        }
    }
    if (a <= 0.01f) return;
    {   /* top right */
        float x = U->W - 28;
        static const char *tips[3] = {"Effects gallery (G)", "Fullscreen (F)", "Exit the visualizer (Esc)"};
        int ids[3] = {VB_GALLERY, VB_FULL, VB_EXIT}, ic[3] = {ICN_GRID, U->viz_full ? ICN_EXPAND : ICN_FULLSCREEN, ICN_CLOSE}, i;
        for (i = 2; i >= 0; i--) {
            x -= 42;
            if (u_hot(Z_VIZ_BTN, ids[i])) u_circle(x + 21, 40, 21, A(0xFFFFFF, (int)(40 * a)));
            else u_circle(x + 21, 40, 21, A(0x000000, (int)(90 * a)));
            draw_icon(ic[i], x + 21, 40, 16, A(0xFFFFFF, (int)(255 * a)));
            u_zone_tip(x, 19, 42, 42, Z_VIZ_BTN, ids[i], CUR_HAND, tips[i]);
            x -= 8;
        }
    }
    {   /* bottom panel */
        static const char *modes[4] = {"Theme", "Mood", "Rainbow", "Custom"};
        float pw = U->W - 40 < 760 ? U->W - 40 : 760, ph = 118, px = (U->W - pw) / 2, py = U->H - ph - 20, x, y;
        char buf[32];
        u_rrect(px, py, pw, ph, 18, A(0x101217, (int)(215 * a)));
        u_srect(px, py, pw, ph, 18, 1, A(0xFFFFFF, (int)(28 * a)));
        u_zone(px, py, pw, ph, Z_BLOCK, 0, CUR_ARROW);
        x = px + 16; y = py + 14;
        button(x, y, 40, 40, ICN_LEFT, "", 0, 1, u_hot(Z_VIZ_BTN, VB_PREV), Z_VIZ_BTN, VB_PREV);
        {
            float nw = pw * 0.34f;
            u_text(EFFECTS[U->viz_effect], x + 46, y, nw, 22, 15, 1, 0xFFFFFF, CV_CENTER | CV_VCENTER | CV_ELLIPSIS);
            snprintf(buf, sizeof(buf), "%d of %d", U->viz_effect + 1, NEFFECTS);
            u_text(buf, x + 46, y + 22, nw, 18, 11.5f, 0, 0xA8ADB8, CV_CENTER | CV_VCENTER);
            u_zone_tip(x + 46, y, nw, 40, Z_VIZ_BTN, VB_GALLERY, CUR_HAND, "Show all effects");
            button(x + 52 + nw, y, 40, 40, ICN_RIGHT, "", 0, 1, u_hot(Z_VIZ_BTN, VB_NEXT), Z_VIZ_BTN, VB_NEXT);
            x += 52 + nw + 56;
        }
        u_circle(x + 20, y + 20, 20, A(u_hot(Z_VIZ_BTN, VB_PLAY) ? mix(P.accent, 0xFFFFFF, 0.15f) : P.accent, 255));
        draw_icon(U->playing ? ICN_PAUSE : ICN_PLAY, x + 20 + (U->playing ? 0 : 1), y + 20, 15, A(P.on_acc, 255));
        u_zone_tip(x, y, 40, 40, Z_VIZ_BTN, VB_PLAY, CUR_HAND, "Play / pause (Space)");
        button(x + 48, y, 40, 40, ICN_NEXT, "", 0, is_music_mix(), u_hot(Z_VIZ_BTN, VB_SKIP), Z_VIZ_BTN, VB_SKIP);
        x += 104;
        {
            float rw = px + pw - 16 - x, tw2 = (rw - 8) / 2;
            int i;
            for (i = 0; i < 2; i++) {
                int on = i == 0 ? U->viz_auto : U->viz_info, hv = u_hot(Z_VIZ_TOGGLE, i);
                float bx = x + i * (tw2 + 8);
                const char *lab = i == 0 ? "Auto-cycle" : "Show info";
                u_rrect(bx, y + 3, tw2, 34, chip_r(34), A(on ? P.accent : hv ? P.hover : P.surf, 255));
                u_text(lab, bx, y + 3, tw2, 34, 12.5f, 1, on ? P.on_acc : P.text, CV_CENTER | CV_VCENTER | CV_ELLIPSIS);
                u_zone_tip(bx, y + 3, tw2, 34, Z_VIZ_TOGGLE, i, CUR_HAND, i == 0 ? "Change effect every 30 seconds" : "Keep the song info on screen");
            }
        }
        x = px + 16; y = py + 66;
        {
            float sw = pw * 0.52f;
            segmented(x, y, sw, modes, 4, U->viz_color_mode, Z_VIZ_SEG, 0);
            x += sw + 10;
            if (U->viz_color_mode == 3) {
                u_circle(x + 17, y + 17, 15, A(U->viz_color, 255));
                u_ring(x + 17, y + 17, 15, 1.5f, A(0xFFFFFF, 120));
                u_zone_tip(x, y, 34, 34, Z_VIZ_BTN, VB_COLOR, CUR_HAND, "Pick the color");
                x += 44;
            }
            u_text("Sensitivity", x, y, 80, 34, 12, 0, 0xA8ADB8, CV_LEFT | CV_VCENTER);
            x += 84;
            slider_draw(x, y + 5, px + pw - 26 - x, U->viz_sens, 1, 1, U->drag_id == Z_VIZ_SLIDER);
            u_zone(x - 10, y, px + pw - 26 - x + 20, 34, Z_VIZ_SLIDER, 0, CUR_HAND);
        }
    }
    if (U->viz_gallery) paint_gallery();
}

/* ------------------------------------------------------------------ */
/* input & storage                                                     */
/* ------------------------------------------------------------------ */
static void set_effect(int e)
{
    U->viz_effect = (e % NEFFECTS + NEFFECTS) % NEFFECTS;
    U->viz_cycle_at = U->now + 30000;
    viz_save();
    plat_invalidate();
}
static void toggle_full(void)
{
    U->viz_full = !U->viz_full;
    plat_set_fullscreen(U->viz_full);
}

int viz_click(Zone *z, float x, float y, int dbl)
{
    (void)y;
    switch (z->id) {
    case Z_VIZ_AREA: if (dbl) toggle_full(); break;
    case Z_VIZ_BTN:
        switch (z->p) {
        case VB_PREV: set_effect(U->viz_effect - 1); break;
        case VB_NEXT: set_effect(U->viz_effect + 1); break;
        case VB_PLAY: set_playing(!U->playing); break;
        case VB_SKIP: if (U->playing) engine_next(U->eng); break;
        case VB_GALLERY: U->viz_gallery = 1; break;
        case VB_GALLERY_CLOSE: U->viz_gallery = 0; break;
        case VB_FULL: toggle_full(); break;
        case VB_EXIT: U->viz_gallery = 0; set_view(VIEW_MAIN); break;
        case VB_COLOR: open_picker(PK_VIZ); break;
        }
        break;
    case Z_VIZ_EFFECT: set_effect(z->p); U->viz_gallery = 0; break;
    case Z_VIZ_SEG: U->viz_color_mode = z->p % 16; if (U->viz_color_mode == 3 && !U->viz_color) U->viz_color = 0x3FC1E8; viz_save(); break;
    case Z_VIZ_TOGGLE:
        if (z->p == 0) { U->viz_auto = !U->viz_auto; U->viz_cycle_at = U->now + 30000; }
        else U->viz_info = !U->viz_info;
        viz_save();
        break;
    case Z_VIZ_SLIDER:
        U->drag_id = z->id; U->drag_p = z->p;
        U->drag_x = z->x + 10; U->drag_w = z->w - 20;
        plat_capture(1);
        viz_drag(z->id, z->p, clampf((x - U->drag_x) / U->drag_w, 0, 1));
        break;
    }
    return 1;
}

void viz_drag(int id, int p, float v)
{
    (void)id; (void)p;
    if (fabsf(v - 0.5f) < 0.03f) v = 0.5f;
    U->viz_sens = v;
    plat_invalidate();
}

int viz_key(int key)
{
    switch (key) {
    case UK_ESC:
        if (U->viz_gallery) U->viz_gallery = 0;
        else if (U->viz_full) toggle_full();
        else set_view(VIEW_MAIN);
        plat_invalidate();
        return 1;
    case UK_LEFT: set_effect(U->viz_effect - 1); return 1;
    case UK_RIGHT: set_effect(U->viz_effect + 1); return 1;
    case 'F': case UK_F11: toggle_full(); return 1;
    case 'G': U->viz_gallery = !U->viz_gallery; plat_invalidate(); return 1;
    case 'I': U->viz_info = !U->viz_info; viz_save(); plat_invalidate(); return 1;
    case 'C': U->viz_color_mode = (U->viz_color_mode + 1) % 4; if (U->viz_color_mode == 3 && !U->viz_color) U->viz_color = 0x3FC1E8; viz_save(); plat_invalidate(); return 1;
    case 'V': set_view(VIEW_MAIN); return 1;
    }
    return 0;
}

void viz_load(void)
{
    char buf[16];
    unsigned c;
    U->viz_effect = plat_cfg_get_int("VizEffect", 0);
    if (U->viz_effect < 0 || U->viz_effect >= NEFFECTS) U->viz_effect = 0;
    U->viz_color_mode = plat_cfg_get_int("VizColorMode", 0) & 3;
    U->viz_auto = plat_cfg_get_int("VizAuto", 0) != 0;
    U->viz_info = plat_cfg_get_int("VizInfo", 1) != 0;
    U->viz_sens = clampf(plat_cfg_get_int("VizSens", 50) / 100.0f, 0, 1);
    U->viz_color = 0x3FC1E8;
    if (plat_cfg_get_str("VizColor", buf, sizeof(buf)) && sscanf(buf, "%x", &c) == 1) U->viz_color = c & 0xFFFFFF;
    U->vz_ref = -30;
}

void viz_save(void)
{
    char buf[16];
    plat_cfg_set_int("VizEffect", U->viz_effect);
    plat_cfg_set_int("VizColorMode", U->viz_color_mode);
    plat_cfg_set_int("VizAuto", U->viz_auto);
    plat_cfg_set_int("VizInfo", U->viz_info);
    plat_cfg_set_int("VizSens", (int)(U->viz_sens * 100 + 0.5f));
    snprintf(buf, sizeof(buf), "%06X", (unsigned)(U->viz_color & 0xFFFFFF));
    plat_cfg_set_str("VizColor", buf);
}
