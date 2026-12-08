/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* Offline tests: render every mood and exercise every control; check levels, NaNs, CPU. */
#include "../src/engine.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SR 44100
#define BUF 1024

static float *buf;
static int fail = 0;

static void write_wav(const char *path, const float *d, long frames)
{
    FILE *f = fopen(path, "wb");
    long i, n = frames * 2;
    unsigned u;
    short s;
    if (!f) return;
    fwrite("RIFF", 1, 4, f); u = 36 + n * 2; fwrite(&u, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f); u = 16; fwrite(&u, 4, 1, f);
    s = 1; fwrite(&s, 2, 1, f); s = 2; fwrite(&s, 2, 1, f);
    u = SR; fwrite(&u, 4, 1, f); u = SR * 4; fwrite(&u, 4, 1, f);
    s = 4; fwrite(&s, 2, 1, f); s = 16; fwrite(&s, 2, 1, f);
    fwrite("data", 1, 4, f); u = n * 2; fwrite(&u, 4, 1, f);
    for (i = 0; i < n; i++) {
        int v = (int)lrintf(d[i] * 32767.0f);
        if (v > 32767) v = 32767;
        if (v < -32768) v = -32768;
        s = (short)v;
        fwrite(&s, 2, 1, f);
    }
    fclose(f);
}

typedef void (*Hook)(Engine *e, double t);

/* render `secs` seconds, calling hook every buffer; returns rms dB from `from` seconds */
static double run(Engine *e, double secs, Hook hook, double from, double *peak_db, double *cpu)
{
    long frames = (long)(secs * SR), pos = 0, i, nan = 0;
    double ss = 0, peak = 0, t0 = clock();
    while (pos < frames) {
        int n = frames - pos > BUF ? BUF : (int)(frames - pos);
        if (hook) hook(e, (double)pos / SR);
        engine_render(e, buf + 2 * pos, n);
        pos += n;
    }
    if (cpu) *cpu = 100.0 * (clock() - t0) / CLOCKS_PER_SEC / secs;
    for (i = (long)(from * SR) * 2; i < 2 * frames; i++) {
        float x = buf[i];
        if (x != x) { nan++; continue; }
        ss += x * x;
        if (fabs(x) > peak) peak = fabs(x);
    }
    if (nan) { printf("  !! %ld NaN samples\n", nan); fail = 1; }
    if (peak > 0.985) { printf("  !! clipping (peak %.3f)\n", peak); }
    if (peak_db) *peak_db = 20 * log10(peak + 1e-12);
    return 10 * log10(ss / (2.0 * (frames - (long)(from * SR))) + 1e-20);
}

static int find(const char *name)
{
    int i;
    for (i = 0; i < MOOD_COUNT; i++) if (!strcmp(engine_mood_name(i), name)) return i;
    printf("!! no mood %s\n", name); exit(1);
}

static Engine *start(int mood, unsigned seed)
{
    Engine *e = engine_create(SR, seed);
    engine_set_volume(e, 0.7f);
    engine_set_mood(e, mood);
    engine_set_playing(e, 1);
    return e;
}

static void hook_switch(Engine *e, double t)
{
    static int last = -1;
    int slot = (int)(t / 3.0);
    if (slot != last) {
        last = slot;
        switch (slot % 7) {
        case 0: engine_set_mood(e, slot % MOOD_COUNT); break;
        case 1: engine_set_blends(e, (slot * 7) % MOOD_COUNT, (slot * 11) % MOOD_COUNT); break;
        case 2: engine_next(e); break;
        case 3: engine_set_parts(e, slot & 15); break;
        case 4: engine_set_energy(e, (slot % 3) * 0.5f); engine_set_tempo(e, 0.85f + 0.1f * (slot % 4)); break;
        case 5: engine_set_playing(e, 0); break;
        case 6: engine_set_playing(e, 1); engine_set_parts(e, PART_ALL); engine_play_vibe(e, slot % MOOD_COUNT, -1, -1, 50, 90, 2); break;
        }
    }
}

static void hook_songs_daytime(Engine *e, double t)
{
    (void)t;
    engine_set_daytime(e, 0.7f, -0.2f, 0.93f);
}

int main(int argc, char **argv)
{
    double secs = argc > 1 ? atof(argv[1]) : 60, pk, cpu, r;
    int m;
    char path[256];
    buf = malloc(sizeof(float) * 2 * SR * 700);

    printf("== every mood (%.0fs each, rms measured after 8 s) ==\n", secs);
    for (m = 0; m < MOOD_COUNT; m++) {
        Engine *e = start(m, 1234 + m * 77);
        EngineInfo in;
        r = run(e, secs, NULL, 8, &pk, &cpu);
        engine_get_info(e, &in);
        printf("%2d %-14s %-11s rms=%6.1f peak=%6.1f cpu=%4.1f%%  %s%s %3d bpm\n", m, engine_mood_name(m),
               engine_category_name(engine_mood_category(m)), r, pk, cpu,
               in.is_music ? engine_key_name(in.key_pc) : "-", in.is_music ? (in.minor ? "m" : " ") : " ", in.bpm);
        sprintf(path, "out/mood_%02d.wav", m);
        write_wav(path, buf, (long)(secs * SR));
        engine_destroy(e);
    }

    printf("== energy / tempo (Focus) ==\n");
    {
        float en[3] = {0.0f, 0.5f, 1.0f};
        int i;
        for (i = 0; i < 3; i++) {
            Engine *e = start(0, 5);
            EngineInfo in;
            engine_set_energy(e, en[i]);
            engine_set_tempo(e, 0.85f + 0.15f * i);
            r = run(e, 60, NULL, 10, &pk, NULL);
            engine_get_info(e, &in);
            printf("energy=%.1f tempo=%.2f -> rms=%.1f peak=%.1f bpm=%d (base %d)\n", en[i], 0.85f + 0.15f * i, r, pk, in.bpm, in.base_bpm);
            engine_destroy(e);
        }
    }

    printf("== parts (Focus): all off -> only background sounds ==\n");
    {
        Engine *e = start(0, 9);
        double a, b;
        a = run(e, 20, NULL, 8, NULL, NULL);
        engine_set_parts(e, 0);
        b = run(e, 20, NULL, 8, NULL, NULL);
        printf("all parts rms=%.1f, no parts rms=%.1f\n", a, b);
        if (b > a - 6) { printf("  !! parts toggle had little effect\n"); fail = 1; }
        engine_destroy(e);
    }

    printf("== blends ==\n");
    {
        const char *sets[6][3] = {{"Focus","Fireplace",0},{"Rainy Café","Japanese",0},{"Fireplace","Focus",0},
                                  {"Brown Noise","Windy Day",0},{"Lo-fi Jazz Hop","Japanese","Rain"},{"Classical","Celtic","Indian"}};
        int i, pairs[6][3];
        for (i = 0; i < 6; i++) { pairs[i][0] = find(sets[i][0]); pairs[i][1] = find(sets[i][1]); pairs[i][2] = sets[i][2] ? find(sets[i][2]) : -1; }
        for (i = 0; i < 6; i++) {
            Engine *e = start(pairs[i][0], 11 + i);
            EngineInfo in;
            engine_set_blends(e, pairs[i][1], pairs[i][2]);
            r = run(e, 40, NULL, 8, &pk, NULL);
            engine_get_info(e, &in);
            printf("%s + %s%s%s: rms=%.1f peak=%.1f music=%d blends=%d,%d\n", engine_mood_name(pairs[i][0]), engine_mood_name(pairs[i][1]),
                   pairs[i][2] >= 0 ? " + " : "", pairs[i][2] >= 0 ? engine_mood_name(pairs[i][2]) : "", r, pk, in.is_music, in.blend, in.blend2);
            sprintf(path, "out/blend_%d.wav", i);
            write_wav(path, buf, 40L * SR);
            engine_destroy(e);
        }
    }

    printf("== songs mode + time of day (Bossa Nova, 9 min) ==\n");
    {
        Engine *e = start(find("Bossa Nova"), 21);
        EngineInfo in;
        long pos = 0, frames = 540L * SR;
        int last_song = 0, gaps = 0, was_gap = 0;
        engine_set_songs(e, 1);
        while (pos < frames) {
            hook_songs_daytime(e, 0);
            engine_render(e, buf + 2 * pos, BUF);
            pos += BUF;
            engine_get_info(e, &in);
            if (in.in_gap && !was_gap) { gaps++; printf("  song %d ended at %.0fs (len %.0fs)\n", in.song_num, pos / (double)SR, in.song_len); }
            was_gap = in.in_gap;
            if (in.song_num != last_song) { last_song = in.song_num; }
        }
        printf("songs started=%d gaps=%d bpm=%d\n", last_song, gaps, in.bpm);
        write_wav("out/songs.wav", buf, frames);
        if (gaps < 2) { printf("  !! expected at least 2 song endings\n"); fail = 1; }
        engine_destroy(e);
    }

    printf("== lock + next + favorite vibe ==\n");
    {
        Engine *e = start(0, 31);
        EngineInfo a, b, c;
        run(e, 5, NULL, 0, NULL, NULL);
        engine_get_info(e, &a);
        engine_set_lock(e, 1);
        run(e, 120, NULL, 0, NULL, NULL);
        engine_get_info(e, &b);
        printf("locked: key %d -> %d, prog %d -> %d\n", a.key_root, b.key_root, a.prog, b.prog);
        engine_next(e);
        run(e, 5, NULL, 0, NULL, NULL);
        engine_get_info(e, &c);
        printf("after next: key %d bpm %d\n", c.key_root, c.base_bpm);
        engine_play_vibe(e, 3, find("Rain"), -1, 52, 63, 1);
        run(e, 5, NULL, 0, NULL, NULL);
        engine_get_info(e, &c);
        printf("vibe -> mood %d key %d bpm %d prog %d\n", c.mood, c.key_root, c.base_bpm, c.prog);
        if (c.mood != 3 || c.key_root != 52 || c.base_bpm != 63) { printf("  !! vibe not applied\n"); fail = 1; }
        engine_destroy(e);
    }

    printf("== anime key lift (3 min) ==\n");
    {
        Engine *e = start(find("Anime"), 41);
        EngineInfo a, b;
        run(e, 3, NULL, 0, NULL, NULL);
        engine_get_info(e, &a);
        r = run(e, 180, NULL, 0, &pk, &cpu);
        engine_get_info(e, &b);
        printf("key %d -> %d after 3 min (bpm %d), rms=%.1f peak=%.1f cpu=%.1f%%\n", a.key_root, b.key_root, b.bpm, r, pk, cpu);
        write_wav("out/anime.wav", buf, 180L * SR);
        if (a.key_root == b.key_root) { printf("  !! no key lift\n"); fail = 1; }
        engine_destroy(e);
    }

    printf("== custom moods ==\n");
    {
        MoodDef d, d2;
        char txt[4096];
        int id, id2, ids[8], n;
        Engine *e;
        engine_get_def(find("Focus"), &d);
        snprintf(d.name, sizeof(d.name), "My Lo-fi");
        d.bpm_lo = 60; d.bpm_hi = 62; d.rain = 0.8f; d.mel_inst = I_FLUTE;
        engine_def_to_text(&d, txt, sizeof(txt));
        if (!engine_def_from_text(txt, &d2) || strcmp(d2.name, "My Lo-fi") || d2.bpm_hi != 62 || d2.mel_inst != I_FLUTE ||
            memcmp(d.prog, d2.prog, sizeof(d.prog))) { printf("  !! text round trip failed\n"); fail = 1; }
        id = engine_custom_save(-1, &d2);
        id2 = engine_custom_save(-1, &d2);
        n = engine_custom_list(ids, 8);
        printf("saved ids %d %d, count %d, name '%s'\n", id, id2, n, engine_mood_name(id));
        e = start(id, 3);
        r = run(e, 20, NULL, 5, &pk, NULL);
        { EngineInfo in; engine_get_info(e, &in); printf("custom plays: rms=%.1f peak=%.1f bpm=%d mood=%d\n", r, pk, in.base_bpm, in.mood); }
        d2.drums = 0; d2.bpm_lo = 90; d2.bpm_hi = 92;
        engine_custom_save(id, &d2);
        engine_refresh(e);
        run(e, 5, NULL, 0, NULL, NULL);
        { EngineInfo in; engine_get_info(e, &in); printf("after live edit bpm=%d\n", in.base_bpm); if (in.base_bpm < 90) { printf("  !! edit not applied\n"); fail = 1; } }
        engine_chime(e, 1);
        run(e, 3, NULL, 0, NULL, NULL);
        engine_custom_delete(id2);
        n = engine_custom_list(ids, 8);
        if (n != 1 || engine_mood_valid(id2)) { printf("  !! delete failed\n"); fail = 1; }
        { float lr[2048]; NoteEvent ev[64]; unsigned since = 0; int k = engine_note_events(e, &since, ev, 64); engine_scope(e, lr, 1024);
          printf("scope ok, %d note events (last midi %d)\n", k, k ? ev[k-1].midi : -1); if (!k) fail = 1; }
        engine_destroy(e);
    }

    printf("== stress: rapid switching of everything (60 s) ==\n");
    {
        Engine *e = start(0, 77);
        r = run(e, 60, hook_switch, 0, &pk, &cpu);
        printf("rms=%.1f peak=%.1f cpu=%.1f%%\n", r, pk, cpu);
        engine_destroy(e);
    }

    free(buf);
    printf(fail ? "FAILED\n" : "ALL OK\n");
    return fail;
}
