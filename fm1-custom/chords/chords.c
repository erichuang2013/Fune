/* SPDX-License-Identifier: MPL-2.0 */
#include "chords.h"
#include "kreisel_engine.h"
#include <string.h>

/* ---- the music ---- */
typedef struct { const char *name, *roman; uint8_t key[3]; } Chord;     /* key: root, third, fifth as key numbers */
static const Chord CH[6] = {
    {"C",  "I",  {7, 11, 14}},     /* C4 E4 G4 */
    {"Dm", "ii", {9, 12, 16}},     /* D4 F4 A4 */
    {"F",  "IV", {0, 4, 7}},       /* F3 A3 C4 */
    {"G",  "V",  {2, 6, 9}},       /* G3 B3 D4 */
    {"Am", "vi", {4, 7, 11}},      /* A3 C4 E4 */
    {"Em", "iii", {11, 14, 18}},   /* E4 G4 B4 */
};
static const uint8_t PROG[BC_PROGS][4] = {{0, 2, 3, 0}, {0, 3, 4, 2}, {0, 4, 2, 3}, {4, 2, 0, 3}, {1, 3, 0, 0},
    {0, 4, 1, 3}, {2, 3, 5, 4}, {0, 5, 2, 3}, {0, 2, 4, 3}, {4, 3, 2, 3}};
static const char *const NOTE[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const uint8_t FINGER[3] = {1, 3, 5};

typedef struct { const char *name; uint32_t uid; const char *preset; uint8_t level, under; } Sound;   /* under: how far free play's and a piece's chords sit below */
static const Sound SND[BC_SOUNDS] = {
    {"電鋼琴", K_UID('e', 'p', 'n', 'o'), "Mellow", 92, 18},
    {"亮電鋼琴", K_UID('e', 'p', 'n', 'o'), "Bright", 94, 19},
    {"爵士風琴", K_UID('K', 'O', 'G', 'N'), "Jazz", 74, 20},
    {"教堂風琴", K_UID('K', 'O', 'G', 'N'), "Church", 70, 22},
    {"弦樂", K_UID('k', 'e', 'n', 's'), "Strings", 70, 24},
    {"柔和合成", K_UID('K', 'A', 'N', 'L'), "Soft Pad", 72, 24},
    {"玻璃鐘", K_UID('K', 'P', 'H', 'S'), "Glass", 76, 20},
    {"合成鍵盤", K_UID('K', 'A', 'N', 'L'), "Poly Keys", 80, 20},
};

static const Chord *chord_at(int prog, int bar) { return &CH[PROG[prog][bar & 3]]; }
static uint32_t mask_of(const Chord *c) { return 1u << c->key[0] | 1u << c->key[1] | 1u << c->key[2]; }
uint32_t bc_chord_mask(int prog, int bar) { return mask_of(chord_at(prog, bar)); }
const char *bc_chord_name(int prog, int bar) { return chord_at(prog, bar)->name; }
const char *bc_sound_name(int i) { return SND[i].name; }

typedef struct { uint16_t t; uint8_t note, dur; } BcEv;       /* note: + 128 the tune's (it lights) */
typedef struct { uint16_t t; const char *name; uint32_t keys; } BcHarm;   /* a chord from t on, and its keys on the bed */
typedef struct { const char *name, *who; const BcEv *ev; const BcHarm *harm; uint16_t n, nharm, len, bpm; uint8_t beats, pickup, light; } BcSong;
#include "bc_songs.h"
const char *bc_song_name(int i) { return SONGS[i].name; }
int bc_song_ticks(int i) { return SONGS[i].len; }
const char *bc_song_chord(const BcApp *b) { return SONGS[b->song].harm[b->harm].name; }

/* A bar as steps. Block: a chord at each hit. Roll: a note a beat (or two a beat), root third fifth third; a two-beat bar always
 * takes two a beat, or the fifth would never be heard. Free play's own chords are always blocks. */
static const uint8_t RHYTHM[3][4] = {{0, 2, 3, 0}, {0, 3, 4, 0}, {0, 3, 4, 6}};   /* in half beats: 2, 3, 4 beats a bar */
static const uint8_t RHYTHM_N[3] = {3, 3, 4};
static int is_roll(const BcApp *b) { return b->mode != BC_FREE && b->style == BC_ROLL; }
static int roll_fast(const BcApp *b) { return b->hits > 0 || b->beats == 2; }
int bc_steps(const BcApp *b)
{
    if (is_roll(b)) return b->beats * (roll_fast(b) ? 2 : 1);
    return b->hits == 0 ? 1 : b->hits == 1 ? 2 : b->hits == 2 ? b->beats : RHYTHM_N[b->beats - 2];
}
static uint32_t step_half(const BcApp *b, int s)      /* when step s starts, in half beats */
{
    if (is_roll(b)) return (uint32_t)(roll_fast(b) ? s : 2 * s);
    if (b->hits == 3) return RHYTHM[b->beats - 2][s];
    if (b->hits == 1) return s ? (uint32_t)(b->beats == 2 ? 2 : 4) : 0u;   /* 2 beats: on 2; 3 and 4: on 3 */
    return (uint32_t)(2 * s);
}
static uint32_t step_mask_at(const BcApp *b, int bar, int s)
{
    const Chord *c = chord_at(b->prog, bar);
    static const uint8_t UPDOWN[4] = {0, 1, 2, 1};
    if (!is_roll(b)) return mask_of(c);
    return 1u << c->key[bc_steps(b) % 4 == 0 ? UPDOWN[s & 3] : s % 3];
}
uint32_t bc_step_mask(const BcApp *b) { return step_mask_at(b, b->bar, b->step); }
static int following(const BcApp *b) { return b->mode == BC_PRACTICE && b->follow; }

/* ---- notes out ---- */
static void put_note(BcApp *b, int track, int note, int vel)
{
    BcNote *n = &b->q[b->qw & 63u];
    if ((uint8_t)(b->qw - b->qr) >= 64u) return;
    n->track = (uint8_t)track; n->note = (uint8_t)note; n->vel = (uint8_t)vel;
    b->qw++;
}
static void put(BcApp *b, int track, int key, int vel) { put_note(b, track, BC_LOW + key, vel); }
int bc_take_note(BcApp *b, BcNote *n)
{
    if (b->qr == b->qw) return 0;
    *n = b->q[b->qr++ & 63u];
    return 1;
}
static void demo_set(BcApp *b, uint32_t m, int again)       /* the machine's keys become m; again: those that stay are struck anew */
{
    int i;
    for (i = 0; i < BC_KEYS; i++) if ((b->demo >> i & 1u) && (again || !(m >> i & 1u))) put(b, BC_TRK_DEMO, i, 0);
    for (i = 0; i < BC_KEYS; i++) if ((m >> i & 1u) && (again || !(b->demo >> i & 1u))) put(b, BC_TRK_DEMO, i, 96);
    b->demo = m;
    b->dirty = 1;
}
/* notes with an end of their own: the bass and the pieces */
static void ring_off(BcApp *b, int i) { put_note(b, b->on[i].track, b->on[i].note, 0); b->on[i].note = 0; b->dirty = 1; }
static void ring_all_off(BcApp *b) { int i; for (i = 0; i < 16; i++) if (b->on[i].note) ring_off(b, i); }
static void ring(BcApp *b, int track, int note, int vel, int off, int dark, int light)
{
    int i, at = -1;
    for (i = 0; i < 16; i++) if (b->on[i].note == note && b->on[i].track == track) ring_off(b, i);
    for (i = 0; i < 16; i++) if (!b->on[i].note) { at = i; break; }
    if (at < 0) return;
    b->on[at].note = (uint8_t)note; b->on[at].track = (uint8_t)track; b->on[at].off = (uint16_t)off; b->on[at].dark = (uint16_t)dark; b->on[at].light = (uint8_t)light;
    put_note(b, track, note, vel);
    b->dirty = 1;
}

/* ---- the run ---- */
static void rewind_all(BcApp *b)
{
    demo_set(b, 0, 0); ring_all_off(b);
    b->bar = b->step = b->done = 0;
    b->fresh = 0; b->acc = 0; b->half = 0;
    b->wrong = -1; b->misses = b->last_misses = 0; b->rounds = 0;
    b->audition_off = 0;
    b->count = 0; b->fhit = b->nhit = 0; b->fstate = b->nstate = b->bar_bad = b->bar_run = b->bars_good = b->last_good = b->feedback = 0;
    b->pos = b->ev = 0; b->harm = 0;
    if (b->click) { put_note(b, BC_TRK_CLICK, b->click, 0); b->click = 0; }
    b->dirty = 1;
}
static void feedback(BcApp *b, int f) { b->feedback = (uint8_t)f; b->fb_ms = b->last_ms; b->dirty = 1; }
#define HALF 30000u                       /* half a beat, in ms x BPM */
#define WINDOW_MS 150u                    /* on the beat: this near */
/* practice with the beat: a step's own time comes. What was pressed for it a little early is already counted */
static void follow_step(BcApp *b, int s)
{
    const uint32_t was = b->bar_run ? step_mask_at(b, s ? b->bar : (b->bar + 3) & 3, s ? s - 1 : bc_steps(b) - 1) : 0;
    uint32_t want;
    if (b->bar_run) {                                        /* the step that ends */
        if (b->fstate == BC_F_NONE) feedback(b, BC_F_MISS);
        if (b->fstate != BC_F_GOOD) b->bar_bad = 1;
        if (s == 0) {
            if (!b->bar_bad) b->bars_good++;
            b->bar_bad = 0;
            if (b->bar == 0) { b->rounds++; b->last_good = b->bars_good; b->bars_good = 0; b->last_misses = b->misses; b->misses = 0; }
        }
    }
    b->bar_run = 1; b->step = (uint8_t)s;
    want = bc_step_mask(b);
    b->fhit = b->nhit; b->fstate = b->nstate; b->nhit = 0; b->nstate = 0;
    if (!is_roll(b) && want != was) b->fhit |= b->held & b->sounding & want;   /* (fingers two chords share may stay) */
    if (!b->fstate && (b->fhit & want) == want) { b->fstate = BC_F_GOOD; feedback(b, BC_F_GOOD); }
}
/* the next step: its keys, and how far off it is (ms x BPM); how long before it a key already counts for it */
static uint32_t follow_next(const BcApp *b, uint32_t *away, uint32_t *lead)
{
    const uint32_t p = b->half * HALF + b->acc, bar = 2u * b->beats * HALF;
    uint32_t at, from, gap;
    if (b->count) { *away = bar - p; *lead = 2u * HALF; return step_mask_at(b, 0, 0); }
    from = step_half(b, b->step) * HALF;
    at = b->step + 1 < bc_steps(b) ? step_half(b, b->step + 1) * HALF : bar;
    gap = (at - from) / 2u;
    *away = at - p; *lead = gap < 2u * HALF ? gap : 2u * HALF;
    return b->step + 1 < bc_steps(b) ? step_mask_at(b, b->bar, b->step + 1) : step_mask_at(b, (b->bar + 1) & 3, 0);
}
static void strike(BcApp *b)             /* what this half beat starts */
{
    const int n = bc_steps(b);
    int s;
    if (following(b)) {
        if (!(b->half & 1u)) {
            if (b->click) put_note(b, BC_TRK_CLICK, b->click, 0);
            b->click = b->half ? 86 : 93; b->click_ms = b->last_ms;    /* D6, the bar's first A6: where a small speaker is loud */
            put_note(b, BC_TRK_CLICK, b->click, 120);
        }
        if (b->count) { b->dirty = 1; return; }
    }
    for (s = 0; s < n; s++)
        if (step_half(b, s) == b->half) {
            if (following(b)) follow_step(b, s);
            else { b->step = (uint8_t)s; demo_set(b, step_mask_at(b, b->bar, s), 1); }
            break;
        }
    if (b->mode == BC_FREE && (b->half == 0 || (b->half == 4 && b->beats == 4)))      /* the bass: the root an octave down */
        { ring_all_off(b); ring(b, BC_TRK_BACK, BC_LOW + chord_at(b->prog, b->bar)->key[0] - 12, 96, 0, 0, 0); }
}
static void song_step(BcApp *b)          /* what sounds at this place of the piece; past its end: the next, or again */
{
    const BcSong *s = &SONGS[b->song];
    int i;
    for (i = 0; i < 16; i++) if (b->on[i].note) { if (b->on[i].off <= b->pos) ring_off(b, i); else if (b->on[i].light && b->on[i].dark <= b->pos) { b->on[i].light = 0; b->dirty = 1; } }
    while (b->harm + 1 < s->nharm && s->harm[b->harm + 1].t <= b->pos) { b->harm++; b->dirty = 1; }
    while (b->ev < s->n && s->ev[b->ev].t <= b->pos) {
        const BcEv *e = &s->ev[b->ev++];
        const int tune = e->note >> 7, dark = e->t + (s->light && s->light < e->dur ? s->light : e->dur);
        ring(b, tune ? BC_TRK_DEMO : BC_TRK_BACK, e->note & 127, tune ? s->light ? 76 : 96 : 72, e->t + e->dur, dark, tune);
    }
}
static void start(BcApp *b)
{
    rewind_all(b);
    b->playing = 1;
    if (b->mode == BC_SONG) { song_step(b); return; }
    if (following(b)) b->count = 1;
    strike(b);
}
void bc_init(BcApp *b)
{
    memset(b, 0, sizeof *b);
    b->mode = BC_LISTEN; b->style = BC_BLOCK; b->beats = 4; b->bpm = 70; b->volume = 80; b->wrong = -1;
    b->song_bpm = SONGS[0].bpm;
    b->battery = -1; b->sound_dirty = 1; b->dirty = 1;
}
static void player_off(BcApp *b)
{
    int i;
    for (i = 0; i < BC_KEYS; i++) if (b->sounding >> i & 1u) put(b, BC_TRK_PLAYER, i, 0);
    b->sounding = 0;
}
static void step_next(BcApp *b)          /* practice, waiting: on to the next step; the last of the fourth bar ends a round */
{
    const uint32_t was = bc_step_mask(b);
    b->done = 0;
    if (++b->step >= bc_steps(b)) {
        b->step = 0;
        if (++b->bar >= 4) { b->bar = 0; b->rounds++; b->last_misses = b->misses; b->misses = 0; }
    }
    /* a new chord may keep the fingers it shares with the last one; the same again must be struck anew */
    b->fresh = !is_roll(b) && bc_step_mask(b) != was ? b->held & b->sounding : 0;
    b->dirty = 1;
}
int bc_playable(const BcApp *b, int key)
{
    static const uint16_t FIVE = 0x295, SEVEN = 0xAB5;       /* C D E G A; C D E F G A B */
    const Chord *c = chord_at(b->prog, b->bar);
    const int pc = (BC_LOW + key) % 12;
    int i;
    for (i = 0; i < 3; i++) if ((BC_LOW + c->key[i]) % 12 == pc) return 2;
    return ((b->seven ? SEVEN : FIVE) >> pc & 1) ? 1 : 0;
}
static void sound_key(BcApp *b, int key) { if (!(b->sounding >> key & 1u)) { put(b, BC_TRK_PLAYER, key, 100); b->sounding |= 1u << key; } }
static void wrong_key(BcApp *b, int key, uint32_t ms) { b->wrong = (int8_t)key; b->wrong_ms = ms; b->misses++; }
static void follow_key(BcApp *b, int key, uint32_t ms)
{
    const uint32_t m = 1u << key, want = b->count ? 0 : bc_step_mask(b);
    uint32_t away, lead;
    const uint32_t next = follow_next(b, &away, &lead);
    if (away <= lead && (next & m)) {                        /* for the step to come */
        sound_key(b, key); b->nhit |= m; b->wrong = -1;
        if (!b->nstate && (b->nhit & next) == next) { b->nstate = away / b->bpm <= WINDOW_MS ? BC_F_GOOD : BC_F_EARLY; feedback(b, b->nstate); }
    } else if (want & m) {
        sound_key(b, key); b->fhit |= m; b->wrong = -1;
        if (!b->fstate && (b->fhit & want) == want) {
            const uint32_t late = b->half * HALF + b->acc - step_half(b, b->step) * HALF;
            b->fstate = late / b->bpm <= WINDOW_MS ? BC_F_GOOD : BC_F_LATE; feedback(b, b->fstate);
        }
    } else wrong_key(b, key, ms);
}
void bc_key(BcApp *b, int key, int down, uint32_t ms)
{
    uint32_t m, want;
    if (key < 0 || key >= BC_KEYS) return;
    m = 1u << key;
    b->dirty = 1;
    if (!down) {
        b->held &= ~m; b->fresh &= ~m;
        if (b->sounding & m) { put(b, BC_TRK_PLAYER, key, 0); b->sounding &= ~m; }
        if (b->done && (bc_step_mask(b) & m)) step_next(b);
        return;
    }
    b->held |= m;
    if (b->menu) return;
    if (b->mode == BC_FREE) { if (bc_playable(b, key)) sound_key(b, key); return; }   /* unlit: silent, and no fuss */
    if (b->mode != BC_PRACTICE) return;                      /* listening: no key is lit to play, none sounds */
    if (following(b) && b->playing) { follow_key(b, key, ms); return; }
    want = bc_step_mask(b);
    if (!(want & m)) {                                       /* not lit: silent, and said so */
        if (!b->done) wrong_key(b, key, ms);
        return;
    }
    sound_key(b, key);
    b->wrong = -1;
    if (following(b)) return;                                /* (before PLAY: the first chord, to find it) */
    b->fresh |= m;
    if (!b->done && (b->fresh & want) == want) {
        b->good_ms = ms ? ms : 1u;
        if (is_roll(b)) step_next(b);
        else b->done = 1;                                    /* the next one lights as a finger lifts */
    }
}
static void halt(BcApp *b) { player_off(b); rewind_all(b); b->playing = 0; }
void bc_button(BcApp *b, int button, uint32_t ms)
{
    b->last_ms = b->last_ms ? b->last_ms : ms;
    if (b->menu) {                                           /* HOME or PLAY: that one */
        if (button != BC_BTN_HOME && button != BC_BTN_PLAY) return;
        b->menu = 0; b->mode = b->menu_at; b->sound_dirty = 1; b->dirty = 1;
        rewind_all(b);
        return;
    }
    switch (button) {
    case BC_BTN_PLAY:
        if (b->mode == BC_PRACTICE && !b->follow) { player_off(b); rewind_all(b); break; }   /* waiting for the player: start over */
        if (b->playing) halt(b); else { player_off(b); start(b); }
        break;
    case BC_BTN_HOME: halt(b); b->menu = 1; b->menu_at = b->mode; break;
    case BC_BTN_EDIT:
        if (b->mode == BC_SONG) return;
        if (b->mode == BC_FREE) { b->seven ^= 1u; break; }
        player_off(b);
        b->style = b->style == BC_ROLL ? BC_BLOCK : BC_ROLL;
        if (b->playing) start(b); else rewind_all(b);
        break;
    default: return;
    }
    b->dirty = 1;
}
static int lim(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void song_pick(BcApp *b, int n) { b->song = (uint8_t)n; b->song_bpm = SONGS[n].bpm; }
void bc_turn(BcApp *b, int enc, int d, uint32_t ms)
{
    const int one = d > 0 ? 1 : -1, song = b->mode == BC_SONG, bpm = d > 1 || d < -1 ? d * 3 : d;
    int restart = 0, v;
    if (!d) return;
    if (b->menu) { if (enc == BC_SELECT || enc == BC_K1) { b->menu_at = (uint8_t)lim(b->menu_at + one, 0, BC_MODES - 1); b->dirty = 1; } return; }
    switch (enc) {
    case BC_K1:
        if (song) { v = lim(b->song + one, 0, BC_SONGS - 1); restart = v != b->song; if (restart) song_pick(b, v); }
        else { v = lim(b->prog + one, 0, BC_PROGS - 1); restart = v != b->prog; b->prog = (uint8_t)v; }
        break;
    case BC_K2: if (song) b->song_bpm = (uint16_t)lim(b->song_bpm + bpm, 40, 160); else b->bpm = (uint16_t)lim(b->bpm + bpm, 40, 160); break;
    case BC_K3: if (song) return; v = lim(b->beats + one, 2, 4); restart = v != b->beats; b->beats = (uint8_t)v; break;
    case BC_K4:
        if (song) { b->once = d > 0; break; }
        {   const int top = is_roll(b) ? 1 : 3, was = b->hits > top ? top : b->hits;
            v = lim(was + one, 0, top); restart = v != b->hits; b->hits = (uint8_t)v; }
        break;
    case BC_SELECT:
        if (b->mode != BC_PRACTICE) return;
        if (b->follow == (d > 0)) return;
        halt(b); b->follow = d > 0; break;
    case BC_SOUND:
        v = lim(b->sound + one, 0, BC_SOUNDS - 1);
        if (v == b->sound) return;
        player_off(b); demo_set(b, 0, 0); ring_all_off(b);
        b->sound = (uint8_t)v; b->sound_dirty = 1;
        if (!b->playing) b->audition_off = ms + 60u;         /* a taste of it, once it is set (bc_tick) */
        break;
    case BC_VOLUME: b->volume = (uint8_t)lim(b->volume + d * 5, 0, 100); b->sound_dirty = 1; b->vol_show = 1; b->vol_ms = ms; break;
    default: return;
    }
    if (restart) { player_off(b); if (b->playing) start(b); else rewind_all(b); }
    b->dirty = 1;
}
void bc_tick(BcApp *b, uint32_t ms)
{
    uint32_t dt = ms - b->last_ms, lit = 0;
    int i;
    b->last_ms = ms;
    if (dt > 500u) dt = 500u;                                /* (after a stall: go on, do not race) */
    if (b->wrong >= 0 && ms - b->wrong_ms > 1200u) { b->wrong = -1; b->dirty = 1; }
    if (b->good_ms && ms - b->good_ms > 700u) { b->good_ms = 0; b->dirty = 1; }
    if (b->feedback && ms - b->fb_ms > 700u) { b->feedback = 0; b->dirty = 1; }
    if (b->click && ms - b->click_ms >= 45u) { put_note(b, BC_TRK_CLICK, b->click, 0); b->click = 0; }
    if (b->vol_show && ms - b->vol_ms > 1200u) { b->vol_show = 0; b->dirty = 1; }
    if (b->audition_off && (int32_t)(ms - b->audition_off) >= 0) {
        if (b->demo) { demo_set(b, 0, 0); b->audition_off = 0; }
        else { demo_set(b, bc_chord_mask(b->prog, b->bar), 0); b->audition_off = ms + 700u; }
    }
    if (b->playing && b->mode == BC_SONG) {
        b->acc += dt * b->song_bpm;                          /* a twelfth of a beat: 5000 */
        while (b->acc >= 5000u) {
            b->acc -= 5000u;
            if (++b->pos % 12u == 0) b->dirty = 1;
            if (b->pos >= SONGS[b->song].len + 12u) {        /* (a beat of rest between) */
                if (!b->once) song_pick(b, (b->song + 1) % BC_SONGS);
                ring_all_off(b); b->pos = b->ev = 0; b->harm = 0; b->acc = 0;
            }
            song_step(b);
        }
    } else if (b->playing) {
        b->acc += dt * b->bpm;
        while (b->acc >= HALF) {
            b->acc -= HALF;
            if (++b->half >= 2u * b->beats) {
                b->half = 0;
                if (b->count) b->count = 0;
                else if (++b->bar >= 4) { b->bar = 0; if (!following(b)) b->rounds++; }
            }
            strike(b);
            b->dirty = 1;
        }
    }
    for (i = 0; i < BC_KEYS; i++) lit = lit * 5u + (uint32_t)(bc_led_key(b, i) & 3) + (uint32_t)(bc_led_key(b, i) >> 5);
    if (lit != b->lit_was) { b->lit_was = lit; b->dirty = 1; }   /* the picture shows what the lights do */
}
uint32_t bc_due(const BcApp *b)
{
    if (!b->playing) return 100000u;
    if (b->mode == BC_SONG) {
        const BcSong *s = &SONGS[b->song];
        return b->ev < s->n && s->ev[b->ev].t > b->pos ? ((s->ev[b->ev].t - b->pos) * 5000u - b->acc) / b->song_bpm : 100000u;
    }
    return (HALF - b->acc) / b->bpm;
}

/* ---- what is remembered ---- */
void bc_config_get(const BcApp *b, uint8_t *c)
{
    memset(c, 0, BC_CFG_BYTES);
    c[0] = 1; c[1] = b->mode; c[2] = b->style; c[3] = b->prog; c[4] = b->beats; c[5] = b->hits; c[6] = b->sound; c[7] = b->volume;
    c[8] = b->follow; c[9] = b->seven; c[10] = b->song; c[11] = b->once; c[12] = (uint8_t)b->bpm;
}
void bc_config_set(BcApp *b, const uint8_t *c)
{
    if (c[0] != 1) return;
    if (c[1] < BC_MODES) b->mode = c[1];
    if (c[2] < 2) b->style = c[2];
    if (c[3] < BC_PROGS) b->prog = c[3];
    if (c[4] >= 2 && c[4] <= 4) b->beats = c[4];
    if (c[5] < 4) b->hits = c[5];
    if (c[6] < BC_SOUNDS) b->sound = c[6];
    if (c[7] <= 100) b->volume = c[7];
    b->follow = c[8] == 1; b->seven = c[9] == 1; b->once = c[11] == 1;
    if (c[10] < BC_SONGS) song_pick(b, c[10]);
    if (c[12] >= 40 && c[12] <= 160) b->bpm = c[12];
    b->sound_dirty = 1; b->dirty = 1;
}

/* ---- the lights ---- */
static uint32_t song_lit(const BcApp *b)                     /* the tune's keys; past the bed, the same note within it */
{
    uint32_t m = 0;
    int i, n;
    for (i = 0; i < 16; i++) if (b->on[i].note && b->on[i].light) {
        for (n = b->on[i].note; n < BC_LOW; ) n += 12;
        while (n >= BC_LOW + BC_KEYS) n -= 12;
        m |= 1u << (n - BC_LOW);
    }
    return m;
}
static int follow_led(const BcApp *b, uint32_t m)
{
    uint32_t away, lead, next = follow_next(b, &away, &lead);
    int v = 0;
    if (!b->count) {
        const uint32_t p = b->half * HALF + b->acc, from = step_half(b, b->step) * HALF, gap = p + away - from;
        const int last = b->step + 1 >= bc_steps(b);
        if (bc_step_mask(b) & m) v = !last && !is_roll(b) && p - from > gap * 7u / 10u ? BC_DIM : BC_FULL;   /* (struck again soon: it blinks) */
        else if (is_roll(b) && (bc_chord_mask(b->prog, b->bar) & m)) v = BC_DIM;
        if (away > 2u * HALF) return v;
    }
    return v ? v : next & m ? BC_DIM : 0;
}
int bc_led_key(const BcApp *b, int key)
{
    const uint32_t m = 1u << key, chord = bc_chord_mask(b->prog, b->bar);
    if (b->menu) return 0;
    if (b->mode == BC_SONG) return (song_lit(b) | b->demo) & m ? BC_FULL : b->playing && (SONGS[b->song].harm[b->harm].keys & m) ? BC_DIM : 0;   /* the tune; its chord dimly */
    if (b->mode == BC_FREE) { const int p = bc_playable(b, key); return p == 2 ? BC_FULL : p ? BC_DIM : 0; }
    if (b->mode == BC_LISTEN) {
        if (b->demo & m) return BC_FULL;
        return b->playing && (chord & m) ? BC_DIM : 0;
    }
    if (b->demo & m) return BC_FULL;
    if (following(b) && b->playing) return follow_led(b, m);
    if (b->done) {                                           /* right: these stay lit; the next chord shows dimly */
        if (bc_step_mask(b) & m) return BC_FULL;
        if (b->step + 1 >= bc_steps(b) && (bc_chord_mask(b->prog, (b->bar + 1) & 3) & m)) return BC_DIM;
        return 0;
    }
    if (bc_step_mask(b) & m) return BC_FULL;
    return is_roll(b) && (chord & m) ? BC_DIM : 0;
}
int bc_led_button(const BcApp *b, int button)
{
    if (button == BC_BTN_PLAY) return b->playing ? ((b->mode == BC_SONG ? b->pos % 12u >= 6u : b->half & 1u) ? BC_DIM : BC_FULL) : BC_DIM;
    if (button == BC_BTN_HOME) return b->menu ? BC_FULL : BC_DIM;
    if (button == BC_BTN_EDIT) return b->mode == BC_SONG ? 0 : (b->mode == BC_FREE ? b->seven : b->style == BC_ROLL) ? BC_FULL : BC_DIM;
    return 0;
}

/* ---- the sound on the tracks ---- */
static int engine_of(uint32_t uid) { int e; for (e = 0; e < k_engine_count(); e++) if (k_engine_uid(e) == uid) return e; return -1; }
static void put_sound(KApp *app, int t, uint32_t uid, const char *preset)
{
    const int e = engine_of(uid);
    int n;
    if (e < 0) return;
    k_track_engine(app, t, e);
    for (n = 0; n < k_factory_count(uid); n++) if (!strcmp(k_factory_name(uid, n), preset)) { k_factory_apply(app, t, n); break; }
}
static int fader(int v) { return v < 1 ? 1 : v > 100 ? 100 : v; }
/* The faders: from 48 up two steps are a decibel. The knob (ALGORITHM) is the machine's part of the mode in hand: the chords shown
 * while listening, free play's chords, a piece's chords, the metronome with the beat; 80 is as designed, 0 none. */
void bc_apply_sound(BcApp *b, KApp *app)
{
    const Sound *s = &SND[b->sound];
    static int8_t last = -1;
    int t, me = s->level, demo, back, click, off = (b->volume - 80) / 2;
    if (!b->sound_dirty) return;
    b->sound_dirty = 0;
    if (last < 0) put_sound(app, BC_TRK_CLICK, K_UID('K', 'L', 'O', 'F'), "Chip Lead");
    if (last != b->sound) { last = (int8_t)b->sound; for (t = 0; t < 3; t++) put_sound(app, t, s->uid, s->preset); }
    click = 100 + (b->volume < 80 ? off : 0);
    if (b->mode == BC_FREE) { me += 6; demo = back = s->level - s->under + off; }                    /* the player well over the chords */
    else if (b->mode == BC_SONG) { demo = s->level + 5; back = s->level - s->under + 5 + off; }       /* the tune well over its chords */
    else { demo = s->level - 5 + off; back = demo; }
    if (!b->volume) { back = 0; click = 0; if (b->mode != BC_SONG) demo = 0; }
    app->params[BC_TRK_PLAYER][K_PAGE_MIXER][0] = (int16_t)fader(me);
    app->params[BC_TRK_DEMO][K_PAGE_MIXER][0] = (int16_t)(demo ? fader(demo) : 0);
    app->params[BC_TRK_BACK][K_PAGE_MIXER][0] = (int16_t)(back ? fader(back) : 0);
    app->params[BC_TRK_CLICK][K_PAGE_MIXER][0] = (int16_t)(click ? fader(click) : 0);
}

/* ---- the picture ---- */
typedef struct { uint16_t cp, off; uint8_t w, h; int8_t x, y; uint8_t adv; } BcGlyph;
typedef struct { const BcGlyph *g; const uint8_t *d; uint16_t n; uint8_t size; } BcFont;
#include "bc_font.h"
#define COL_BG 0xFF101012u
#define COL_TEXT 0xFFF0F0F2u
#define COL_GREY 0xFFA0A0A8u
#define COL_BOX 0xFF2A2A30u
#define COL_TEAL 0xFF5DCAA5u
#define COL_TEAL_BOX 0xFF0A5C49u
#define COL_FULL 0xFFFFA020u
#define COL_DIM 0xFFFFE0A8u
#define COL_WHITE 0xFFC8C8CCu
#define COL_INK 0xFF402000u
#define COL_GOOD 0xFF40D070u
#define COL_BAD 0xFFFF5040u

static uint32_t utf8(const char **s)
{
    const uint8_t *p = (const uint8_t *)*s;
    uint32_t c = p[0];
    if (c < 0x80u) { *s += 1; return c; }
    if (c < 0xE0u) { *s += 2; return (c & 31u) << 6 | (p[1] & 63u); }
    *s += 3;
    return (c & 15u) << 12 | (p[1] & 63u) << 6 | (p[2] & 63u);
}
static const BcGlyph *glyph(const BcFont *f, uint32_t cp)
{
    int lo = 0, hi = f->n - 1;
    while (lo <= hi) { const int m = (lo + hi) / 2; if (f->g[m].cp == cp) return &f->g[m]; if (f->g[m].cp < cp) lo = m + 1; else hi = m - 1; }
    return 0;
}
static int text_w(const BcFont *f, const char *s)
{
    int w = 0;
    while (*s) { const BcGlyph *g = glyph(f, utf8(&s)); if (g) w += g->adv; }
    return w;
}
/* align -1: x is the left, 0 the middle, 1 the right; returns the end */
static int text(GCanvas *c, const BcFont *f, int x, int y, const char *s, uint32_t col, int align)
{
    if (align >= 0) x -= align ? text_w(f, s) : text_w(f, s) / 2;
    while (*s) {
        const BcGlyph *g = glyph(f, utf8(&s));
        int i, j, k = 0;
        if (!g) continue;
        for (j = 0; j < g->h; j++)
            for (i = 0; i < g->w; i++, k++) {
                const uint32_t v = f->d[g->off + (k >> 1)] >> ((k & 1) * 4) & 15u;
                const int px = x + g->x + i, py = y + g->y + j;
                if (!v || px < 0 || py < 0 || px >= c->w || py >= c->h) continue;
                {   gpix_t *p = &c->px[py * c->w + px];
                    const uint32_t o = GPIX_RGB(*p), n = 15u - v;
                    const uint32_t r = ((col >> 16 & 255u) * v + (o >> 16 & 255u) * n) / 15u, gr = ((col >> 8 & 255u) * v + (o >> 8 & 255u) * n) / 15u,
                                   bl = ((col & 255u) * v + (o & 255u) * n) / 15u;
                    *p = GPIX(0xFF000000u | r << 16 | gr << 8 | bl); }
            }
        x += g->adv;
    }
    return x;
}
static char *num(char *o, unsigned v) { char t[6]; int n = 0; do t[n++] = (char)('0' + v % 10u); while (v /= 10u); while (n) *o++ = t[--n]; *o = 0; return o; }
static char *add(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }
static int is_black(int key) { const int pc = (BC_LOW + key) % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
static const char *note_name(int key) { return NOTE[(BC_LOW + key) % 12]; }

static void draw_keys(const BcApp *b, GCanvas *c, int x, int y, int h)
{
    const Chord *ch = chord_at(b->prog, b->bar);
    const uint32_t step = b->mode == BC_PRACTICE ? bc_step_mask(b) : ~0u;
    int k, w = 0, f;
    for (k = 0; k < BC_KEYS; k++) {
        const int lv = bc_led_key(b, k), good = (b->sounding >> k & 1u) && (step >> k & 1u), bad = b->wrong == k;
        const uint32_t col = bad ? COL_BAD : good ? COL_GOOD : lv == BC_FULL ? COL_FULL : lv ? COL_DIM : COL_WHITE;
        if (is_black(k)) continue;
        g_rrect(c, x + w * 14, y, 13, h, 2, col);
        if (lv || bad || good) text(c, &BCF_XS, x + w * 14 + 7, y + h - 15, note_name(k), COL_INK, 0);
        if (b->mode == BC_LISTEN || b->mode == BC_PRACTICE)
            for (f = 0; f < 3; f++)
                if (ch->key[f] == k && (lv || good)) { char t[4]; num(t, FINGER[f]); text(c, &BCF_XS, x + w * 14 + 7, y + h + 1, t, lv == BC_FULL ? COL_FULL : COL_GREY, 0); }
        w++;
    }
    for (k = 0, w = 0; k < BC_KEYS; k++) {
        if (!is_black(k)) { w++; continue; }
        g_fill(c, x + w * 14 - 5, y, 9, h * 58 / 100, b->wrong == k ? COL_BAD : bc_led_key(b, k) == BC_FULL ? COL_FULL : bc_led_key(b, k) ? COL_DIM : 0xFF18181Au);
    }
}
static void setting(GCanvas *c, int i, const char *label, const char *value)
{
    text(c, &BCF_XS, 30 + 60 * i, 209, label, COL_GREY, 0);
    text(c, &BCF_S, 30 + 60 * i, 221, value, COL_TEXT, 0);
}
static const char *const MODE[BC_MODES] = {"聽", "跟練", "自由彈奏", "歌曲欣賞"};
static const char *const MODE_WHAT[BC_MODES] = {"播放和弦進行", "照燈號練和弦", "跟著伴奏即興", "六首古典名曲"};
static void draw_menu(const BcApp *b, GCanvas *c)
{
    int i;
    text(c, &BCF_S, 120, 6, "選擇模式", COL_TEAL, 0);
    for (i = 0; i < BC_MODES; i++) {
        const int on = i == b->menu_at;
        g_rrect(c, 12, 32 + 43 * i, 216, 38, 6, on ? COL_TEAL_BOX : COL_BOX);
        text(c, &BCF_S, 24, 41 + 43 * i, MODE[i], on ? 0xFFFFFFFFu : COL_GREY, -1);
        text(c, &BCF_XS, 218, 44 + 43 * i, MODE_WHAT[i], on ? 0xFFC8F5E4u : COL_GREY, 1);
    }
    text(c, &BCF_XS, 120, 214, "轉 SELECT 選擇，按 HOME 確定", COL_TEXT, 0);
}
static void volume_text(const BcApp *b, char *t)
{
    char *o = add(t, following(b) ? "節拍器音量 " : b->mode == BC_FREE ? "伴奏音量 " : b->mode == BC_SONG ? "和弦音量 " : "示範音量 ");
    num(o, b->volume);
}
static void draw_song(const BcApp *b, GCanvas *c)
{
    const BcSong *s = &SONGS[b->song];
    const int bar = 12 * s->beats, bars = (s->len - s->pickup) / bar, in = b->pos < s->pickup;
    const int at = b->pos >= s->len ? bars : in ? 1 : (b->pos - s->pickup) / bar + 1, beat = in ? s->beats - 1 : (b->pos - s->pickup) % bar / 12;
    char t[32], *o;
    int i;
    text(c, &BCF_T, 8, 24, s->name, COL_TEXT, -1);
    text(c, &BCF_XS, 232, 32, s->who, COL_GREY, 1);
    text(c, &BCF_K, 8, 54, bc_song_chord(b), COL_FULL, -1);
    if (b->harm + 1 < s->nharm) { text(c, &BCF_XS, 232, 54, "下一個", COL_GREY, 1); text(c, &BCF_M, 232, 66, s->harm[b->harm + 1].name, COL_TEXT, 1); }
    o = add(t, "第 "); o = num(o, (unsigned)at); o = add(o, " / "); o = num(o, (unsigned)bars); add(o, " 小節");
    if (b->vol_show) volume_text(b, t);
    text(c, &BCF_S, 8, 99, b->playing || b->vol_show ? t : "按 PLAY 播放", b->playing && !b->vol_show ? COL_TEXT : COL_TEAL, -1);
    for (i = 0; i < s->beats; i++) g_rrect(c, 232 - 11 * (s->beats - i) + 3, 106, 8, 8, 4, b->playing && i <= beat ? COL_TEAL : 0xFF484850u);
    g_rrect(c, 8, 125, 224, 7, 3, COL_BOX);
    if (b->pos) g_rrect(c, 8, 125, 8 + 216 * lim(b->pos, 0, s->len) / s->len, 7, 3, COL_TEAL);
    draw_keys(b, c, 8, 139, 46);
    text(c, &BCF_XS, 120, 189, "深色＝旋律　淺色＝和弦", COL_GREY, 0);
    num(t, b->song + 1u); setting(c, 0, "歌曲", t);
    num(t, b->song_bpm); setting(c, 1, "速度", t);
    o = num(t, s->beats); add(o, " 拍"); setting(c, 2, "拍數", t);
    setting(c, 3, "播放", b->once ? "單曲" : "連續");
}
void bc_draw(const BcApp *b, GCanvas *c, uint32_t ms)
{
    static const char *const FB[5] = {"", "準！", "太早了", "太晚了", "漏了一次"};
    static const uint32_t FBC[5] = {0, COL_GOOD, COL_FULL, COL_FULL, COL_BAD};
    const Chord *ch = chord_at(b->prog, b->bar), *nx = chord_at(b->prog, (b->bar + 1) & 3);
    const int last_step = b->step + 1 >= bc_steps(b), run = following(b) && b->playing;
    char t[64], *o;
    int i, x;
    (void)ms;
    g_fill(c, 0, 0, c->w, c->h, COL_BG);
    if (b->menu) { draw_menu(b, c); return; }
    g_fill(c, 0, 207, 240, 33, 0xFF1C1C20u);
    /* the top line */
    x = text(c, &BCF_S, 8, 3, MODE[b->mode], COL_TEAL, -1);
    if (b->mode == BC_FREE) text(c, &BCF_S, x + 8, 3, b->seven ? "七音" : "五音", COL_TEXT, -1);
    else if (b->mode != BC_SONG) {
        x = text(c, &BCF_S, x + 8, 3, is_roll(b) ? "輪奏" : "同時按", COL_TEXT, -1);
        if (b->mode == BC_PRACTICE && b->follow) text(c, &BCF_S, x + 6, 3, "跟拍", COL_FULL, -1);
    }
    x = 232;
    if (b->battery >= 0) {
        g_rrect_frame(c, 212, 6, 18, 10, 2, COL_GREY, COL_BG); g_fill(c, 230, 9, 2, 4, COL_GREY);
        g_fill(c, 214, 8, lim(b->battery, 0, 4) * 14 / 4, 6, b->charging ? COL_GOOD : b->battery < 2 ? COL_BAD : COL_GREY);
        x = 206;
    }
    text(c, &BCF_S, x, 3, SND[b->sound].name, COL_GREY, 1);
    if (b->mode == BC_SONG) { draw_song(b, c); return; }
    /* the chord in hand, the next */
    if (run && b->count) { num(t, b->half / 2u + 1u); text(c, &BCF_L, 8, 22, t, COL_FULL, -1); text(c, &BCF_S, 60, 44, "預備", COL_FULL, -1); nx = ch; }
    else {
        text(c, &BCF_L, 8, 22, ch->name, COL_TEXT, -1);
        o = add(t, ch->roman); add(o, " 級"); text(c, &BCF_S, 118, 30, t, COL_GREY, -1);
    }
    text(c, &BCF_XS, 232, 28, "下一個", COL_GREY, 1);
    text(c, &BCF_M, 232, 41, nx->name, COL_TEXT, 1);
    /* what to do */
    if (b->vol_show) { volume_text(b, t); text(c, &BCF_S, 8, 86, t, COL_TEAL, -1); }
    else if (b->mode == BC_LISTEN) text(c, &BCF_S, 8, 86, b->playing ? "請看燈號，聽和弦" : "按 PLAY 開始聽", COL_TEAL, -1);
    else if (b->mode == BC_FREE) text(c, &BCF_S, 8, 86, b->playing ? "亮的鍵都能彈" : "按 PLAY 開始伴奏", COL_TEAL, -1);
    else if (b->wrong >= 0) { o = add(t, "不是 "); o = add(o, note_name(b->wrong)); add(o, "，看亮的鍵"); text(c, &BCF_S, 8, 86, t, COL_BAD, -1); }
    else if (run && b->feedback) text(c, &BCF_S, 8, 86, FB[b->feedback], FBC[b->feedback], -1);
    else if (following(b) && !run) text(c, &BCF_S, 8, 86, "按 PLAY，跟著拍子彈", COL_TEAL, -1);
    else if (b->done) text(c, &BCF_S, 8, 86, last_step ? "對了！放開換下一個" : "對了！放開再按一次", COL_GOOD, -1);
    else {
        o = add(t, "請按 ");
        for (i = 0; i < 3; i++) if (bc_step_mask(b) >> ch->key[i] & 1u) { o = add(o, note_name(ch->key[i])); *o++ = ' '; *o = 0; }
        if (is_roll(b)) for (i = 0; i < 3; i++) if (bc_step_mask(b) >> ch->key[i] & 1u) { o = num(o, FINGER[i]); add(o, " 指"); }
        text(c, &BCF_S, 8, 86, t, COL_FULL, -1);
    }
    /* beats while it runs, strikes while it waits */
    {   const int wait = b->mode == BC_PRACTICE && !b->follow, n = wait ? bc_steps(b) : b->beats, at = wait ? b->step : (int)(b->half / 2u);
        for (i = 0; i < n; i++) {
            const int on = wait ? i < at || (i == at && b->done) : b->playing && i <= at;
            g_rrect(c, 232 - 11 * (n - i) + 3, 74, 8, 8, 4, on ? COL_TEAL : i == at && wait ? COL_FULL : 0xFF484850u);
        }
    }
    /* the four bars */
    for (i = 0; i < 4; i++) {
        const int on = i == b->bar && !(run && b->count);
        g_rrect(c, 8 + 57 * i, 108, 53, 25, 5, on ? COL_TEAL_BOX : COL_BOX);
        text(c, &BCF_S, 8 + 57 * i + 26, 111, bc_chord_name(b->prog, i), on ? 0xFFC8F5E4u : COL_GREY, 0);
    }
    draw_keys(b, c, 8, 139, 46);
    if (b->mode == BC_FREE) text(c, &BCF_XS, 120, 189, "深色＝和弦音　淺色＝也好聽", COL_GREY, 0);
    if (b->mode == BC_PRACTICE && b->rounds && !(run && b->count)) {
        o = add(t, "完成 "); o = num(o, b->rounds); add(o, " 輪"); text(c, &BCF_XS, 118, 52, t, COL_TEAL, -1);
        if (b->follow) { o = add(t, "對 "); o = num(o, b->last_good); add(o, " / 4 小節"); }
        else { o = add(t, "上輪按錯 "); num(o, b->last_misses); }
        text(c, &BCF_XS, 118, 67, t, COL_GREY, -1);
    }
    /* K1..K4 */
    num(t, b->prog + 1u); setting(c, 0, "進行", t);
    num(t, b->bpm); setting(c, 1, "速度", t);
    o = num(t, b->beats); add(o, " 拍"); setting(c, 2, "拍數", t);
    if (is_roll(b)) setting(c, 3, "每拍", roll_fast(b) ? "2 音" : "1 音");
    else setting(c, 3, "每小節", b->hits == 0 ? "1 次" : b->hits == 1 ? "2 次" : b->hits == 2 ? "每拍" : "節奏");
}
