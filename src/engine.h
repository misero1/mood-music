/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* engine.h - real-time generative mood music engine (platform independent) */
#ifndef MOODMUSIC_ENGINE_H
#define MOODMUSIC_ENGINE_H

#define MOOD_COUNT 35          /* built-in moods have ids 0 .. MOOD_COUNT-1 */
#define CUSTOM_BASE 1000       /* moods you create get ids from here up */
#define CATEGORY_COUNT 4   /* 0 Study, 1 Genres, 2 World, 3 Sounds only */

enum { PART_DRUMS = 1, PART_BASS = 2, PART_CHORDS = 4, PART_MELODY = 8, PART_ALL = 15 };

typedef struct Engine Engine;

/* instruments */
enum { I_PAD, I_KEYS, I_BELL, I_PLUCK, I_BASS, I_KICK, I_SNARE, I_HAT,
       I_LEAD, I_PIANO, I_KOTO, I_GUITAR, I_FLUTE, I_SQUARE, I_CHIPBASS,
       I_HORN, I_HARP, I_MUSICBOX, I_SITAR, I_TANPURA, I_TABLA_HI, I_TABLA_LO, I_TIMPANI, I_DIZI,
       I_CRASH, I_COUNT };

/* a mood is just a set of parameters (see moods.h for the built-in ones) */
typedef struct {
    char name[48], desc[96];
    int category;
    int bpm_lo, bpm_hi;
    float swing; int swing8;
    int steps;                          /* 16 = 4/4, 12 = 3/4 (0 = 16) */
    int scale;
    signed char prog[4][4];             /* chord progressions as scale degrees */
    int bars_per_chord;
    float pad, keys, arp, bass, drums, mel, drone;    /* layer levels */
    int keys_style, bass_style, drum_style, arp_style;
    int mel_inst, keys_inst, arp_inst, bass_inst;     /* 0 = default instrument */
    int arp_base, mel_oct;                            /* 0 = default */
    float mel_density;
    int ninth;                          /* 1 = allow 9ths, 0 = 7ths, -1 = plain triads */
    float rev_mix, rev_room, rev_damp, dly_keys, dly_fb;
    float master_cut, pad_cut, wow, pluck_decay, gain;
    float rain, vinyl, air, stream, birds, fire, ocean, wind, thunder, insects, noise;
    int noise_color;                    /* 0 brown, 1 pink, 2 white */
    unsigned color;                     /* accent colour shown in the app (0xRRGGBB) */
    int mel_double;                     /* instrument doubling the melody an octave up (0 = none) */
    int modulate;                       /* 1 = lift the key a whole step every 32 bars */
} MoodDef;

typedef struct { unsigned seq; int midi, inst, part; float vel, delay; } NoteEvent;

typedef struct {
    int mood, blend, blend2; /* blends = -1 when not used (up to three moods mixed) */
    int bpm;                /* effective tempo (after tempo slider / time of day) */
    int key_root;           /* MIDI note of the key's root */
    int key_pc;             /* 0 = C ... 11 = B */
    int minor;
    int base_bpm, prog;     /* for favorites */
    int playing, is_music, has_ambience;
    int song_num, in_gap;   /* songs mode */
    float song_pos, song_len;
    float level;            /* smoothed output RMS, 0..1 */
} EngineInfo;

Engine *engine_create(int sample_rate, unsigned seed);
void    engine_destroy(Engine *e);

/* All setters are safe to call from a UI thread while another thread renders. */
void engine_set_mood(Engine *e, int mood);            /* starts the mood fresh, clears any blend */
void engine_set_blend(Engine *e, int mood);           /* blend one other mood in, -1 = off */
void engine_set_blends(Engine *e, int b1, int b2);    /* blend up to two other moods in */
void engine_next(Engine *e);                           /* new key / chords / melody in the same mood */
void engine_play_vibe(Engine *e, int mood, int blend, int blend2, int key_root, int bpm, int prog);
void engine_set_playing(Engine *e, int playing);
void engine_set_volume(Engine *e, float volume);      /* 0..1 */
void engine_set_ambience(Engine *e, float level);     /* background sounds 0..1, 0.5 = default */
void engine_set_energy(Engine *e, float energy);      /* 0 = chill, 0.5 = default, 1 = lively */
void engine_set_tempo(Engine *e, float mul);          /* 0.85 .. 1.15 */
void engine_set_parts(Engine *e, int mask);           /* PART_* bits */
void engine_set_lock(Engine *e, int locked);          /* keep key and chords */
void engine_set_songs(Engine *e, int on);             /* 3-4 minute tracks with endings */
void engine_set_daytime(Engine *e, float brightness, float energy_bias, float tempo_mul);
void engine_get_info(Engine *e, EngineInfo *info);

/* Render interleaved stereo float samples (-1..1). Call from the audio thread. */
void engine_render(Engine *e, float *out, int frames);

const char *engine_mood_name(int mood);
const char *engine_mood_desc(int mood);
int         engine_mood_category(int mood);
int         engine_mood_is_music(int mood);
int         engine_mood_has_ambience(int mood);
const char *engine_category_name(int cat);
const char *engine_key_name(int pc);
int         engine_mood_valid(int mood);
int         engine_mood_is_custom(int mood);
const char *engine_inst_name(int inst);

/* custom moods (shared by all engines; call from the UI thread) */
int  engine_get_def(int mood, MoodDef *out);
int  engine_custom_save(int id, const MoodDef *def);     /* id < 0 creates a new mood; returns its id */
void engine_custom_delete(int id);
int  engine_custom_list(int *ids, int max);              /* returns how many exist */
void engine_refresh(Engine *e);                          /* a definition changed: update what is playing */
void engine_def_to_text(const MoodDef *d, char *out, int n);
int  engine_def_from_text(const char *txt, MoodDef *d);

/* timer chime: 0 = focus starts, 1 = break starts, 2 = long break (plays even when paused) */
void engine_chime(Engine *e, int kind);

/* for visualizers: the most recent output samples (interleaved L R) and newly started notes */
int  engine_scope(Engine *e, float *lr, int frames);
int  engine_note_events(Engine *e, unsigned *since, NoteEvent *out, int max);
unsigned    engine_mood_color(int mood);   /* 0xRRGGBB */

#endif
