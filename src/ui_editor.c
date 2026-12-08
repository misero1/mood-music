/* Mood Music - Copyright (C) 2026 misero1
 * SPDX-License-Identifier: GPL-3.0-only */
/* ui_editor.c - the mood creator: build your own mood with live preview */
#include "ui_internal.h"

enum { ES_TEMPO, ES_VARIETY, ES_SWING, ES_PAD, ES_PAD_BRIGHT, ES_KEYS, ES_ARP, ES_BASS, ES_DRUMS, ES_MEL, ES_MEL_BUSY, ES_DRONE,
       ES_REVERB, ES_ROOM, ES_ECHO, ES_BRIGHT, ES_WOBBLE, ES_LOUD, ES_TEX0 };
enum { ET_PAD, ET_KEYS, ET_ARP, ET_BASS, ET_DRUMS, ET_MEL, ET_DRONE, ET_MODULATE };
enum { SG_TIME, SG_CHORDLEN, SG_COLOR, SG_OCT, SG_NOISE };
enum { EB_BACK, EB_PREVIEW, EB_CANCEL, EB_SAVE, EB_DELETE };

static const char *TEX_NAMES[11] = {"Rain", "Vinyl crackle", "Air", "Stream", "Birds", "Fireplace", "Ocean", "Wind", "Thunder", "Insects", "Noise"};
static const char *SCALE_NAMES[7] = {"Major (bright)", "Minor (moody)", "Dorian (jazzy minor)", "Japanese (hirajoshi)",
                                     "Lydian (dreamy)", "Mixolydian (folk)", "Pentatonic (simple)"};
typedef struct { const char *name; signed char p[4][4]; } ProgPreset;
static const ProgPreset PROGS[] = {
    {"Pop: I V vi IV", {{0,4,5,3},{5,3,0,4},{0,4,5,3},{0,3,4,4}}},
    {"Royal road: IV V iii vi", {{3,4,2,5},{3,4,2,5},{5,3,4,0},{3,4,0,5}}},
    {"Jazz: ii V I", {{1,4,0,0},{1,4,0,5},{2,5,1,4},{0,5,1,4}}},
    {"Lo-fi: ii V I vi", {{1,4,0,5},{3,2,1,4},{0,5,1,4},{3,4,2,5}}},
    {"Melancholy: vi IV I V", {{5,3,0,4},{5,3,0,4},{5,2,3,4},{5,4,3,4}}},
    {"Epic: i VI III VII", {{0,5,2,6},{0,5,3,4},{0,3,5,6},{5,3,0,4}}},
    {"Dreamy: I IV", {{0,3,0,3},{0,3,0,3},{0,4,3,0},{3,0,3,0}}},
    {"Floating: I II", {{0,1,0,1},{0,1,0,1},{0,4,5,1},{5,4,0,1}}},
    {"Folk: I bVII IV I", {{0,6,3,0},{0,6,0,6},{0,3,0,6},{3,0,6,0}}},
    {"Canon: I V vi iii", {{0,4,5,2},{3,0,3,4},{0,4,5,2},{3,0,3,4}}},
    {"Vamp: i iv", {{0,3,0,3},{0,3,0,3},{0,3,0,4},{0,3,0,3}}},
    {"Drone: one chord", {{0,0,0,0},{0,0,0,0},{0,0,0,0},{0,0,0,0}}},
};
#define NPROGS ((int)(sizeof(PROGS) / sizeof(PROGS[0])))

typedef struct { int value; const char *name; } Opt;
static const Opt KEYS_INST[] = {{I_KEYS, "Electric piano"}, {I_PIANO, "Piano"}, {I_GUITAR, "Nylon guitar"}, {I_HARP, "Harp"}, {I_PLUCK, "Pluck synth"}, {I_BELL, "Bell"}};
static const Opt KEYS_STYLE[] = {{3, "Long, gentle chords"}, {1, "Lo-fi comping"}, {2, "Jazz comping"}, {4, "Bossa nova rhythm"}, {5, "House stabs"}};
static const Opt ARP_INST[] = {{I_PLUCK, "Pluck synth"}, {I_PIANO, "Piano"}, {I_KOTO, "Koto / guzheng"}, {I_HARP, "Harp"}, {I_MUSICBOX, "Music box"},
                               {I_SQUARE, "Chiptune"}, {I_BELL, "Bell"}, {I_GUITAR, "Nylon guitar"}, {I_KEYS, "Electric piano"}};
static const Opt ARP_STYLE[] = {{1, "Fast (16th notes)"}, {2, "Steady (8th notes)"}, {3, "Sparse and gentle"}};
static const Opt BASS_INST[] = {{I_BASS, "Bass"}, {I_PIANO, "Piano"}, {I_HARP, "Harp"}, {I_CHIPBASS, "Chiptune bass"}, {I_GUITAR, "Nylon guitar"}};
static const Opt BASS_STYLE[] = {{0, "Long notes"}, {1, "Lo-fi"}, {2, "Walking (jazz)"}, {3, "Driving 8ths"}, {4, "Syncopated"},
                                 {5, "Funk (city pop)"}, {6, "Bossa nova"}, {7, "House off-beat"}, {8, "Rock octaves"}};
static const Opt DRUM_STYLE[] = {{1, "Lo-fi hip hop"}, {2, "Jazz brushes"}, {3, "Four on the floor"}, {4, "Minimal pulse"}, {5, "Pop groove"},
                                 {6, "Bossa nova"}, {7, "House"}, {8, "Tabla"}, {9, "Bodhran (3/4)"}, {10, "Cinematic timpani"}, {11, "Pop rock"}};
static const Opt MEL_INST[] = {{I_KEYS, "Electric piano"}, {I_PIANO, "Piano"}, {I_BELL, "Bell"}, {I_PLUCK, "Pluck synth"}, {I_LEAD, "Synth lead"},
                               {I_FLUTE, "Flute"}, {I_DIZI, "Dizi flute"}, {I_SITAR, "Sitar"}, {I_HORN, "Horn"}, {I_MUSICBOX, "Music box"},
                               {I_SQUARE, "Chiptune"}, {I_HARP, "Harp"}, {I_KOTO, "Koto"}, {I_GUITAR, "Nylon guitar"}};
static const Opt MEL_DOUBLE[] = {{0, "No doubling"}, {I_BELL, "Bell an octave up"}, {I_MUSICBOX, "Music box"}, {I_PLUCK, "Pluck synth"}, {I_FLUTE, "Flute"}};
#define NOPT(a) ((int)(sizeof(a) / sizeof(a[0])))

static float ed_mem[7];
static int preview_pending;   /* a change waiting to be pushed to the live preview */
static double preview_last;

static const char *opt_name(const Opt *o, int n, int v)
{
    int i;
    for (i = 0; i < n; i++) if (o[i].value == v) return o[i].name;
    return o[0].name;
}
static void opt_list(int owner, const Opt *o, int n, int sel, float x, float y, float w)
{
    int i;
    dd_open_list(owner, x, y, w, sel, 0);
    for (i = 0; i < n; i++) dd_add(o[i].name, o[i].value);
}
static int prog_preset(void)
{
    int i;
    for (i = 0; i < NPROGS; i++) if (!memcmp(PROGS[i].p, U->ed.prog, sizeof(U->ed.prog))) return i;
    return -1;
}
static float *tex_ptr(int i)
{
    MoodDef *d = &U->ed;
    float *t[11] = {&d->rain, &d->vinyl, &d->air, &d->stream, &d->birds, &d->fire, &d->ocean, &d->wind, &d->thunder, &d->insects, &d->noise};
    return t[i];
}
static float *layer_ptr(int l)
{
    MoodDef *d = &U->ed;
    float *t[7] = {&d->pad, &d->keys, &d->arp, &d->bass, &d->drums, &d->mel, &d->drone};
    return t[l];
}

/* the editor works on U->ed; every change is pushed to the preview mood so you hear it */
static void apply_preview(void)
{
    MoodDef d = U->ed;
    /* keep combinations the engine supports */
    if (d.steps == 12) {
        if (d.drums > 0) d.drum_style = 9;
        d.bass_style = 0;
        if (d.keys > 0) d.keys_style = 3;
    } else if (d.drum_style == 9) d.drum_style = 1;
    if (d.keys > 0 && d.keys_style == 0) d.keys_style = 3;
    if (d.arp > 0 && d.arp_style == 0) d.arp_style = 2;
    if (d.drums > 0 && d.drum_style == 0) d.drum_style = 1;
    if (d.mel > 0 && d.mel_inst == 0) d.mel_inst = I_KEYS;
    if (d.bpm_hi < d.bpm_lo) d.bpm_hi = d.bpm_lo;
    U->ed = d;
    if (U->ed_preview >= 0) {
        engine_custom_save(U->ed_preview, &U->ed);
        engine_refresh(U->eng);
    }
    U->ed_dirty = 1;
    plat_invalidate();
}

void editor_open(int mood_id, int copy_from)
{
    MoodDef d;
    if (mood_id >= 0 && engine_get_def(mood_id, &d)) U->ed_id = mood_id;
    else {
        if (!engine_get_def(copy_from, &d)) engine_get_def(0, &d);
        U->ed_id = -1;
        if (copy_from >= 0 && copy_from < MOOD_COUNT) {
            char nm[48];
            snprintf(nm, sizeof(nm), "My %.40s", d.name);
            snprintf(d.name, sizeof(d.name), "%s", nm);
        } else snprintf(d.name, sizeof(d.name), "My mood");
        d.category = 0;
    }
    U->ed = d;
    {
        int i;
        for (i = 0; i < 7; i++) ed_mem[i] = *layer_ptr(i) > 0 ? *layer_ptr(i) : 0.6f;
    }
    field_set(&U->ed_name, d.name);
    field_set(&U->ed_desc, d.desc);
    U->ed_name.all = U->ed_desc.all = 0;
    U->ed_tab = U->ed_id >= 0 ? mood_tab(U->ed_id) : (U->tab < U->ntabs ? U->tab : 0);
    if (U->ed_tab < 0) U->ed_tab = 0;
    U->ed_prev_mood = U->mood; U->ed_prev_blend = U->blend; U->ed_prev_blend2 = U->blend2; U->ed_prev_playing = U->playing;
    U->ed_preview = engine_custom_save(-1, &d);
    U->ed_dirty = 0;
    U->ed_scroll = U->ed_scroll_target = 0;
    U->ed_content_h = 0;
    set_view(VIEW_EDITOR);
    U->mood = -1;   /* force a restart into the preview */
    choose_mood(U->ed_preview);
}

static void editor_close(void)
{
    preview_pending = 0;
    if (U->ed_preview >= 0) engine_custom_delete(U->ed_preview);
    U->ed_preview = -1;
    U->focus = NULL;
    set_view(VIEW_MAIN);
}

void editor_cancel(void)
{
    int prev = U->ed_prev_mood;
    editor_close();
    U->mood = -1;
    if (!engine_mood_valid(prev)) prev = 0;
    choose_mood(prev);
    if (U->ed_prev_blend >= 0) set_blends(U->ed_prev_blend, U->ed_prev_blend2);
    if (!U->ed_prev_playing) set_playing(0);
}

static void editor_save(void)
{
    int id, was_playing = U->playing;
    u8cpy(U->ed.name, sizeof(U->ed.name), U->ed_name.len ? U->ed_name.buf : "My mood");
    u8cpy(U->ed.desc, sizeof(U->ed.desc), U->ed_desc.len ? U->ed_desc.buf : "My own mood");
    apply_preview();
    U->ed.category = 0;
    if (U->ed_id >= 0) {
        id = engine_custom_save(U->ed_id, &U->ed);
        if (mood_tab(id) != U->ed_tab) { tab_remove_mood(id); tab_add_mood(U->ed_tab, id); }
    } else {
        id = engine_custom_save(-1, &U->ed);
        tab_add_mood(U->ed_tab, id);
    }
    editor_close();
    U->tab = U->ed_tab;
    save_custom_moods();
    save_layout();
    U->mood = -1;
    choose_mood(id);
    if (!was_playing) set_playing(0);
    save_settings();
    toast("Mood saved");
}


void editor_field_changed(Field *f)
{
    if (f == &U->ed_name) u8cpy(U->ed.name, sizeof(U->ed.name), f->buf);
    else u8cpy(U->ed.desc, sizeof(U->ed.desc), f->buf);
    U->ed_dirty = 1;
}

/* ---------------- slider mapping ---------------- */
static float get_v(int id)
{
    MoodDef *d = &U->ed;
    switch (id) {
    case ES_TEMPO: return (d->bpm_lo - 40) / 140.0f;
    case ES_VARIETY: return (d->bpm_hi - d->bpm_lo) / 16.0f;
    case ES_SWING: return d->swing / 0.3f;
    case ES_PAD: return d->pad;
    case ES_PAD_BRIGHT: return (d->pad_cut - 500) / 2700.0f;
    case ES_KEYS: return d->keys;
    case ES_ARP: return d->arp;
    case ES_BASS: return d->bass;
    case ES_DRUMS: return d->drums;
    case ES_MEL: return d->mel;
    case ES_MEL_BUSY: return (d->mel_density - 0.05f) / 0.55f;
    case ES_DRONE: return d->drone;
    case ES_REVERB: return d->rev_mix / 0.7f;
    case ES_ROOM: return (d->rev_room - 0.5f) / 0.45f;
    case ES_ECHO: return d->dly_fb > 0 ? (d->dly_fb - 0.1f) / 0.45f : 0;
    case ES_BRIGHT: return logf(d->master_cut / 2500.0f) / logf(12000.0f / 2500.0f);
    case ES_WOBBLE: return d->wow / 0.004f;
    case ES_LOUD: return (d->gain - 0.5f) / 3.0f;
    default: return *tex_ptr(id - ES_TEX0) / 1.5f;
    }
}
static void set_v(int id, float v)
{
    MoodDef *d = &U->ed;
    v = clampf(v, 0, 1);
    switch (id) {
    case ES_TEMPO: { int span = d->bpm_hi - d->bpm_lo; d->bpm_lo = 40 + (int)(v * 140 + 0.5f); d->bpm_hi = d->bpm_lo + span; break; }
    case ES_VARIETY: d->bpm_hi = d->bpm_lo + (int)(v * 16 + 0.5f); break;
    case ES_SWING: d->swing = v * 0.3f; break;
    case ES_PAD: d->pad = v; break;
    case ES_PAD_BRIGHT: d->pad_cut = 500 + v * 2700; break;
    case ES_KEYS: d->keys = v; break;
    case ES_ARP: d->arp = v; break;
    case ES_BASS: d->bass = v; break;
    case ES_DRUMS: d->drums = v; break;
    case ES_MEL: d->mel = v; break;
    case ES_MEL_BUSY: d->mel_density = 0.05f + v * 0.55f; break;
    case ES_DRONE: d->drone = v; break;
    case ES_REVERB: d->rev_mix = v * 0.7f; break;
    case ES_ROOM: d->rev_room = 0.5f + v * 0.45f; break;
    case ES_ECHO: d->dly_fb = v > 0.01f ? 0.1f + v * 0.45f : 0; d->dly_keys = v * 0.45f; break;
    case ES_BRIGHT: d->master_cut = 2500.0f * powf(12000.0f / 2500.0f, v); break;
    case ES_WOBBLE: d->wow = v * 0.004f; break;
    case ES_LOUD: d->gain = 0.5f + v * 3.0f; break;
    default: *tex_ptr(id - ES_TEX0) = v * 1.5f; break;
    }
    if (id >= ES_PAD && id <= ES_DRONE && id != ES_PAD_BRIGHT && id != ES_MEL_BUSY) {
        static const int map[] = {0, -1, 1, 2, 3, 4, 5, -1, 6};
        int l = map[id - ES_PAD];
        if (l >= 0 && v > 0) ed_mem[l] = v;
    }
}
static void slider_value(int id, char *out, int n)
{
    MoodDef *d = &U->ed;
    switch (id) {
    case ES_TEMPO: snprintf(out, n, "%d BPM", d->bpm_lo); break;
    case ES_VARIETY: snprintf(out, n, d->bpm_hi > d->bpm_lo ? "up to +%d BPM" : "fixed", d->bpm_hi - d->bpm_lo); break;
    case ES_BRIGHT: snprintf(out, n, "%d%%", (int)(get_v(id) * 100 + .5f)); break;
    default: snprintf(out, n, "%d%%", (int)(get_v(id) * 100 + .5f)); break;
    }
}

/* ---------------- painting ---------------- */
static float ed_slider(float x, float y, float w, const char *label, int id, const char *lo, const char *hi)
{
    char v[32];
    slider_value(id, v, sizeof(v));
    return labelled_slider(x, y, w, label, v, get_v(id), Z_ED_SLIDER, id, lo, hi);
}

static float labelled_dd(float x, float y, float w, const char *label, const char *value, int owner)
{
    u_text(label, x, y, w, 18, 12, 0, P.text2, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
    dropdown_box(x, y + 20, w, 38, value, owner, NULL);
    return y + 66;
}

static float layer(float x, float y, float w, const char *name, const char *desc, int layer_id, int level_slider)
{
    float lv = *layer_ptr(layer_id);
    int on = lv > 0, hv = u_hot(Z_ED_TOGGLE, layer_id);
    surface(x - 12, y - 8, w + 24, 0, 0, 0, 0, 0);
    u_text(name, x, y, w - 60, 22, 14.5f, 1, on ? P.text : P.text2, CV_LEFT | CV_VCENTER);
    u_text(desc, x, y + 22, w - 64, 18, 12, 0, P.text2, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
    toggle_draw(x + w - 44, y + 6, on, hv);
    u_zone(x + w - 52, y, 60, 36, Z_ED_TOGGLE, layer_id, CUR_HAND);
    y += 48;
    if (on && level_slider >= 0) y = ed_slider(x, y, w, "Level", level_slider, NULL, NULL);
    return y;
}

static float col_basics(float x, float y, float w)
{
    char buf[64];
    int p = prog_preset();
    y = section("BASICS", x, y, w);
    u_text("Name", x, y, w, 18, 12, 0, P.text2, CV_LEFT | CV_VCENTER);
    field_draw(&U->ed_name, x, y + 20, w, 40, 2);
    y += 70;
    u_text("Description", x, y, w, 18, 12, 0, P.text2, CV_LEFT | CV_VCENTER);
    field_draw(&U->ed_desc, x, y + 20, w, 40, 3);
    y += 72;
    y = color_row(x, y, w, "Color", U->ed.color, PK_MOOD, 0);
    y += 6;
    y = labelled_dd(x, y, (w - 12) / 2, "Show it in tab", U->ed_tab < U->ntabs ? U->tabs[U->ed_tab].name : "Study", DD_ED_TAB);
    labelled_dd(x + (w + 12) / 2, y - 66, (w - 12) / 2, "Start from another mood", "Copy settings\xe2\x80\xa6", DD_ED_FROM);
    y += 10;

    y = section("RHYTHM & HARMONY", x, y, w);
    y = ed_slider(x, y, w, "Tempo", ES_TEMPO, "Slow", "Fast");
    y = ed_slider(x, y, w, "Tempo variety", ES_VARIETY, NULL, NULL);
    y = ed_slider(x, y, w, "Swing", ES_SWING, "Straight", "Swung");
    {
        static const char *t[2] = {"4/4", "3/4 waltz"};
        u_text("Time", x, y, w, 18, 12, 0, P.text2, CV_LEFT | CV_VCENTER);
        segmented(x, y + 20, w, t, 2, U->ed.steps == 12, Z_ED_SEG, SG_TIME);
        y += 66;
    }
    y = labelled_dd(x, y, w, "Scale", SCALE_NAMES[U->ed.scale < 0 || U->ed.scale > 6 ? 0 : U->ed.scale], DD_ED_SCALE);
    y = labelled_dd(x, y, w, "Chord progression", p >= 0 ? PROGS[p].name : "Custom (from the copied mood)", DD_ED_PROG);
    {
        static const char *l[3] = {"1 bar", "2 bars", "4 bars"};
        static const char *c[3] = {"Triads", "7ths", "9ths"};
        int bl = U->ed.bars_per_chord >= 4 ? 2 : U->ed.bars_per_chord >= 2 ? 1 : 0;
        u_text("Each chord lasts", x, y, w, 18, 12, 0, P.text2, CV_LEFT | CV_VCENTER);
        segmented(x, y + 20, w, l, 3, bl, Z_ED_SEG, SG_CHORDLEN);
        y += 66;
        u_text("Chord color", x, y, w, 18, 12, 0, P.text2, CV_LEFT | CV_VCENTER);
        segmented(x, y + 20, w, c, 3, U->ed.ninth < 0 ? 0 : U->ed.ninth == 0 ? 1 : 2, Z_ED_SEG, SG_COLOR);
        y += 70;
    }
    y = toggle_row(x, y, w, "Lift the key every 32 bars", "Like a final chorus. Great for upbeat moods.", U->ed.modulate, Z_ED_TOGGLE, ET_MODULATE);
    y += 10;

    y = section("SOUND & SPACE", x, y, w);
    y = ed_slider(x, y, w, "Reverb", ES_REVERB, "Dry", "Wet");
    y = ed_slider(x, y, w, "Room size", ES_ROOM, "Small", "Huge");
    y = ed_slider(x, y, w, "Echo", ES_ECHO, "None", "Lots");
    y = ed_slider(x, y, w, "Brightness", ES_BRIGHT, "Warm", "Bright");
    y = ed_slider(x, y, w, "Tape wobble", ES_WOBBLE, "Clean", "Lo-fi");
    snprintf(buf, sizeof(buf), "%.1fx", U->ed.gain);
    y = labelled_slider(x, y, w, "Loudness", buf, get_v(ES_LOUD), Z_ED_SLIDER, ES_LOUD, "Quieter", "Louder");
    return y;
}

static float col_instruments(float x, float y, float w)
{
    MoodDef *d = &U->ed;
    float hw = (w - 12) / 2;
    int three = d->steps == 12;
    y = section("INSTRUMENTS", x, y, w);
    y = layer(x, y, w, "Pads & strings", "Soft sustained chords underneath", 0, ES_PAD);
    if (d->pad > 0) y = ed_slider(x, y, w, "Pad brightness", ES_PAD_BRIGHT, "Dark", "Bright");
    y += 6;
    y = layer(x, y, w, "Chords", "Piano, guitar or keys playing the harmony", 1, ES_KEYS);
    if (d->keys > 0) {
        labelled_dd(x, y, hw, "Instrument", opt_name(KEYS_INST, NOPT(KEYS_INST), d->keys_inst ? d->keys_inst : I_KEYS), DD_ED_KEYS_INST);
        y = labelled_dd(x + hw + 12, y, hw, "Rhythm", three ? "Long chords (3/4)" : opt_name(KEYS_STYLE, NOPT(KEYS_STYLE), d->keys_style), DD_ED_KEYS_STYLE);
    }
    y += 6;
    y = layer(x, y, w, "Arpeggio", "Broken chords: running notes", 2, ES_ARP);
    if (d->arp > 0) {
        labelled_dd(x, y, hw, "Instrument", opt_name(ARP_INST, NOPT(ARP_INST), d->arp_inst ? d->arp_inst : I_PLUCK), DD_ED_ARP_INST);
        y = labelled_dd(x + hw + 12, y, hw, "Pattern", opt_name(ARP_STYLE, NOPT(ARP_STYLE), d->arp_style), DD_ED_ARP_STYLE);
    }
    y += 6;
    y = layer(x, y, w, "Bass", "The low line that holds it together", 3, ES_BASS);
    if (d->bass > 0) {
        labelled_dd(x, y, hw, "Instrument", opt_name(BASS_INST, NOPT(BASS_INST), d->bass_inst ? d->bass_inst : I_BASS), DD_ED_BASS_INST);
        y = labelled_dd(x + hw + 12, y, hw, "Style", three ? "Long notes (3/4)" : opt_name(BASS_STYLE, NOPT(BASS_STYLE), d->bass_style), DD_ED_BASS_STYLE);
    }
    y += 6;
    y = layer(x, y, w, "Drums", "From soft brushes to four-on-the-floor", 4, ES_DRUMS);
    if (d->drums > 0) y = labelled_dd(x, y, w, "Beat", three ? "Bodhran (3/4)" : opt_name(DRUM_STYLE, NOPT(DRUM_STYLE), d->drum_style), DD_ED_DRUM_STYLE);
    y += 6;
    y = layer(x, y, w, "Melody", "A tune made up on the spot", 5, ES_MEL);
    if (d->mel > 0) {
        static const char *o[3] = {"Low", "Normal", "High"};
        int oct = d->mel_oct == -1 ? 0 : d->mel_oct >= 24 ? 2 : 1;
        labelled_dd(x, y, hw, "Instrument", opt_name(MEL_INST, NOPT(MEL_INST), d->mel_inst), DD_ED_MEL_INST);
        y = labelled_dd(x + hw + 12, y, hw, "Doubling", opt_name(MEL_DOUBLE, NOPT(MEL_DOUBLE), d->mel_double), DD_ED_MEL_DOUBLE);
        y = ed_slider(x, y, w, "How busy", ES_MEL_BUSY, "Few notes", "Many notes");
        u_text("Range", x, y, w, 18, 12, 0, P.text2, CV_LEFT | CV_VCENTER);
        segmented(x, y + 20, w, o, 3, oct, Z_ED_SEG, SG_OCT);
        y += 66;
    }
    y += 6;
    y = layer(x, y, w, "Drone", "A tanpura hum on the root note", 6, ES_DRONE);
    if (three) {
        u_text("In 3/4 the drums play a bodhran pattern and bass and chords hold long notes.", x, y, w, 36, 12, 0, P.text2, CV_LEFT | CV_WRAP);
        y += 40;
    }
    y += 10;

    y = section("BACKGROUND SOUNDS", x, y, w);
    {
        int i;
        for (i = 0; i < 11; i++) y = ed_slider(x, y, w, TEX_NAMES[i], ES_TEX0 + i, NULL, NULL);
        if (d->noise > 0) {
            static const char *n[3] = {"Brown", "Pink", "White"};
            u_text("Noise color", x, y, w, 18, 12, 0, P.text2, CV_LEFT | CV_VCENTER);
            segmented(x, y + 20, w, n, 3, d->noise_color, Z_ED_SEG, SG_NOISE);
            y += 66;
        }
    }
    return y;
}

void editor_paint(void)
{
    float M = U->W >= 900 ? 28 : 20, top = 84, view = U->H - top, x, w, y0, ya, yb;
    int two = U->W >= 880;
    char title[96];
    if (U->ed_content_h > 0) {   /* clamp with last frame's height before drawing, so a big jump never shows an empty page */
        float maxs0 = U->ed_content_h - view;
        if (maxs0 < 0) maxs0 = 0;
        U->ed_scroll_target = clampf(U->ed_scroll_target, 0, maxs0);
        U->ed_scroll = clampf(U->ed_scroll, 0, maxs0);
    }
    /* top bar */
    button(M, 22, 96, 40, ICN_BACK, "Back", 0, 1, u_hot(Z_ED_BTN, EB_BACK), Z_ED_BTN, EB_BACK);
    snprintf(title, sizeof(title), "%s", U->ed_id >= 0 ? "Edit mood" : "New mood");
    u_text(title, M + 112, 22, 300, 40, 22, 1, P.text, CV_LEFT | CV_VCENTER);
    {
        float bx = U->W - M - 130;
        button(bx, 22, 130, 40, ICN_SAVE, "Save mood", 1, 1, u_hot(Z_ED_BTN, EB_SAVE), Z_ED_BTN, EB_SAVE);
        bx -= 106;
        button(bx, 22, 98, 40, 0, "Cancel", 0, 1, u_hot(Z_ED_BTN, EB_CANCEL), Z_ED_BTN, EB_CANCEL);
        bx -= 138;
        button(bx, 22, 130, 40, U->playing ? ICN_PAUSE : ICN_PLAY, U->playing ? "Pause" : "Preview", 0, 1, u_hot(Z_ED_BTN, EB_PREVIEW), Z_ED_BTN, EB_PREVIEW);
        if (U->W >= 980) {
            EngineInfo in;
            char live[80];
            engine_get_info(U->eng, &in);
            if (U->playing) snprintf(live, sizeof(live), "Live preview \xc2\xb7 %s %s \xc2\xb7 %d BPM", engine_key_name(in.key_pc), in.minor ? "minor" : "major", in.bpm);
            else snprintf(live, sizeof(live), "Press Preview to hear changes as you make them");
            u_text(live, M + 112 + u_textw(title, 22, 1) + 20, 22, bx - (M + 112 + u_textw(title, 22, 1) + 30), 40, 12.5f, 0, P.text2, CV_LEFT | CV_VCENTER | CV_ELLIPSIS);
        }
    }
    u_rect(0, top - 8, U->W, 1, A(P.line, 255));

    u_zone(0, top, U->W, view, Z_ED_AREA, 0, CUR_ARROW);
    u_clip(0, top - 7, U->W, view + 7);
    y0 = top + 12 - U->ed_scroll;
    if (two) {
        float cw = (U->W - 2 * M - 40) / 2;
        surface(M, y0 - 4, cw + 16, 0, 0, 0, 0, 0);
        ya = col_basics(M + 8, y0, cw);
        yb = col_instruments(M + cw + 40, y0, cw);
        u_rect(M + cw + 20, y0, 1, (ya > yb ? ya : yb) - y0, A(P.line, 255));
        x = M + 8; w = cw;
    } else {
        w = U->W - 2 * M - 16;
        x = M + 8;
        ya = col_basics(x, y0, w);
        yb = col_instruments(x, ya + 10, w);
        ya = yb;
    }
    {
        float yend = ya > yb ? ya : yb;
        if (U->ed_id >= 0) {
            uint32_t keep = P.accent, keep_on = P.on_acc;
            P.accent = 0xE5484D; P.on_acc = 0xFFFFFF;
            button(x, yend + 10, 180, 40, ICN_DELETE, "Delete this mood", 1, 1, u_hot(Z_ED_BTN, EB_DELETE), Z_ED_BTN, EB_DELETE);
            P.accent = keep; P.on_acc = keep_on;
            yend += 60;
        }
        U->ed_content_h = yend - y0 + 40;
        (void)w;
    }
    u_unclip();
    {
        float maxs = U->ed_content_h - view;
        if (maxs < 0) maxs = 0;
        U->ed_scroll_target = clampf(U->ed_scroll_target, 0, maxs);
        U->ed_scroll = clampf(U->ed_scroll, 0, maxs);
        if (maxs > 0) {
            float th = view * view / U->ed_content_h, ty = top + (view - th) * (U->ed_scroll / maxs);
            u_rrect(U->W - 9, ty, 4, th, 2, A(P.text2, 90));
        }
    }
}

/* ---------------- input ---------------- */
void editor_wheel(float notches)
{
    U->ed_scroll_target -= notches * 100;
    if (U->ed_scroll_target < 0) U->ed_scroll_target = 0;
    plat_invalidate();
}

int editor_key(int key)
{
    if (key == UK_ESC) {
        if (U->ed_dirty) open_dialog(DLG_DISCARD_EDIT, "Discard changes?", "You have unsaved changes to this mood.", "Discard", 0, NULL, 1, 0);
        else editor_cancel();
        return 1;
    }
    if (key == UK_SPACE) { set_playing(!U->playing); return 1; }
    if (key == UK_DOWN) { editor_wheel(-1); return 1; }
    if (key == UK_UP) { editor_wheel(1); return 1; }
    return 0;
}

void editor_color_changed(void);
/* While a slider is dragged the preview is rebuilt at most ~16 times a second, not on every mouse message */
void editor_flush(void)
{
    if (preview_pending) { preview_pending = 0; preview_last = U->now; apply_preview(); }
}
void editor_flush_if_due(void)
{
    if (preview_pending && U->now - preview_last >= 60) editor_flush();
}
void editor_color_changed(void) { U->ed_dirty = 1; preview_pending = 1; editor_flush_if_due(); plat_invalidate(); }
void editor_drag(int id, int p, float v)
{
    (void)id;
    set_v(p, v);
    U->ed_dirty = 1;
    preview_pending = 1;
    editor_flush_if_due();
    plat_invalidate();
}

int editor_click(Zone *z, float x, float y, int dbl)
{
    MoodDef *d = &U->ed;
    (void)y; (void)dbl;
    switch (z->id) {
    case Z_ED_BTN:
        switch (z->p) {
        case EB_BACK: case EB_CANCEL:
            if (U->ed_dirty) open_dialog(DLG_DISCARD_EDIT, "Discard changes?", "You have unsaved changes to this mood.", "Discard", 0, NULL, 1, 0);
            else editor_cancel();
            break;
        case EB_PREVIEW: set_playing(!U->playing); break;
        case EB_SAVE: editor_save(); break;
        case EB_DELETE: {
            char msg[200];
            snprintf(msg, sizeof(msg), "Delete \"%s\"? This can't be undone.", d->name);
            {
                int id = U->ed_id;
                editor_close();
                U->mood = -1;
                choose_mood(engine_mood_valid(U->ed_prev_mood) && U->ed_prev_mood != id ? U->ed_prev_mood : 0);
                open_dialog(DLG_DELETE_MOOD, "Delete mood", msg, "Delete", 0, NULL, 1, id);
            }
            break;
        }
        }
        break;
    case Z_ED_SLIDER:
        U->drag_id = z->id; U->drag_p = z->p;
        U->drag_x = z->x + 10; U->drag_w = z->w - 20;
        plat_capture(1);
        editor_drag(z->id, z->p, clampf((x - U->drag_x) / U->drag_w, 0, 1));
        break;
    case Z_ED_TOGGLE:
        if (z->p == ET_MODULATE) d->modulate = !d->modulate;
        else {
            float *lv = layer_ptr(z->p);
            if (*lv > 0) { ed_mem[z->p] = *lv; *lv = 0; }
            else *lv = ed_mem[z->p] > 0 ? ed_mem[z->p] : 0.6f;
        }
        apply_preview();
        break;
    case Z_ED_SEG: {
        int seg = z->p / 16, o = z->p % 16;
        if (seg == SG_TIME) d->steps = o ? 12 : 16;
        else if (seg == SG_CHORDLEN) d->bars_per_chord = o == 2 ? 4 : o == 1 ? 2 : 1;
        else if (seg == SG_COLOR) d->ninth = o == 0 ? -1 : o == 1 ? 0 : 1;
        else if (seg == SG_OCT) d->mel_oct = o == 0 ? -1 : o == 1 ? 0 : 24;
        else d->noise_color = o;
        apply_preview();
        break;
    }
    case Z_DD_BOX: {
        float dx = z->x, dy = z->y + z->h + 4, dw = z->w;
        int i;
        if (U->dd_open && U->dd_owner == z->p) { U->dd_open = 0; break; }
        switch (z->p) {
        case DD_ED_TAB:
            dd_open_list(DD_ED_TAB, dx, dy, dw, U->ed_tab, 0);
            for (i = 0; i < U->ntabs; i++) dd_add(U->tabs[i].name, i);
            break;
        case DD_ED_FROM: {
            int n, *ids = custom_ids(&n);
            dd_open_list(DD_ED_FROM, dx, dy, dw < 240 ? 240 : dw, -999, 0);
            for (i = 0; i < MOOD_COUNT; i++) dd_add(engine_mood_name(i), i);
            for (i = 0; i < n; i++) if (ids[i] != U->ed_preview) dd_add(engine_mood_name(ids[i]), ids[i]);
            free(ids);
            break;
        }
        case DD_ED_SCALE:
            dd_open_list(DD_ED_SCALE, dx, dy, dw, d->scale, 0);
            for (i = 0; i < 7; i++) dd_add(SCALE_NAMES[i], i);
            break;
        case DD_ED_PROG:
            dd_open_list(DD_ED_PROG, dx, dy, dw, prog_preset(), 0);
            for (i = 0; i < NPROGS; i++) dd_add(PROGS[i].name, i);
            break;
        case DD_ED_KEYS_INST: opt_list(DD_ED_KEYS_INST, KEYS_INST, NOPT(KEYS_INST), d->keys_inst ? d->keys_inst : I_KEYS, dx, dy, dw); break;
        case DD_ED_KEYS_STYLE: if (d->steps != 12) opt_list(DD_ED_KEYS_STYLE, KEYS_STYLE, NOPT(KEYS_STYLE), d->keys_style, dx, dy, dw); break;
        case DD_ED_ARP_INST: opt_list(DD_ED_ARP_INST, ARP_INST, NOPT(ARP_INST), d->arp_inst ? d->arp_inst : I_PLUCK, dx, dy, dw); break;
        case DD_ED_ARP_STYLE: opt_list(DD_ED_ARP_STYLE, ARP_STYLE, NOPT(ARP_STYLE), d->arp_style, dx, dy, dw); break;
        case DD_ED_BASS_INST: opt_list(DD_ED_BASS_INST, BASS_INST, NOPT(BASS_INST), d->bass_inst ? d->bass_inst : I_BASS, dx, dy, dw); break;
        case DD_ED_BASS_STYLE: if (d->steps != 12) opt_list(DD_ED_BASS_STYLE, BASS_STYLE, NOPT(BASS_STYLE), d->bass_style, dx, dy, dw); break;
        case DD_ED_DRUM_STYLE: if (d->steps != 12) opt_list(DD_ED_DRUM_STYLE, DRUM_STYLE, NOPT(DRUM_STYLE) - 0, d->drum_style, dx, dy, dw); break;
        case DD_ED_MEL_INST: opt_list(DD_ED_MEL_INST, MEL_INST, NOPT(MEL_INST), d->mel_inst, dx, dy, dw); break;
        case DD_ED_MEL_DOUBLE: opt_list(DD_ED_MEL_DOUBLE, MEL_DOUBLE, NOPT(MEL_DOUBLE), d->mel_double, dx, dy, dw); break;
        }
        break;
    }
    }
    return 1;
}

void editor_dropdown(int owner, int v)
{
    MoodDef *d = &U->ed;
    switch (owner) {
    case DD_ED_TAB: U->ed_tab = v; U->ed_dirty = 1; break;
    case DD_ED_FROM: {
        MoodDef src;
        if (engine_get_def(v, &src)) {
            char name[48], desc[96];
            unsigned color = d->color;
            memcpy(name, d->name, sizeof(name));
            memcpy(desc, d->desc, sizeof(desc));
            *d = src;
            memcpy(d->name, name, sizeof(name));
            memcpy(d->desc, desc, sizeof(desc));
            d->color = color;
            {
                int i;
                for (i = 0; i < 7; i++) ed_mem[i] = *layer_ptr(i) > 0 ? *layer_ptr(i) : 0.6f;
            }
            toast("Settings copied. Name and color kept.");
        }
        break;
    }
    case DD_ED_SCALE: d->scale = v; break;
    case DD_ED_PROG: if (v >= 0 && v < NPROGS) memcpy(d->prog, PROGS[v].p, sizeof(d->prog)); break;
    case DD_ED_KEYS_INST: d->keys_inst = v; break;
    case DD_ED_KEYS_STYLE: d->keys_style = v; break;
    case DD_ED_ARP_INST: d->arp_inst = v; break;
    case DD_ED_ARP_STYLE: d->arp_style = v; break;
    case DD_ED_BASS_INST: d->bass_inst = v; break;
    case DD_ED_BASS_STYLE: d->bass_style = v; break;
    case DD_ED_DRUM_STYLE: d->drum_style = v; break;
    case DD_ED_MEL_INST: d->mel_inst = v; break;
    case DD_ED_MEL_DOUBLE: d->mel_double = v; break;
    }
    apply_preview();
}
