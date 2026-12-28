/* SPDX-License-Identifier: MPL-2.0 */
#include "chords.h"
#include "kreisel_engine.h"
#include <string.h>

/* ---- the music ---- */
typedef struct { const char *name, *roman; uint8_t key[3]; } Chord;     /* key: root, third, fifth as key numbers */
static const Chord CH[5] = {
    {"C",  "I",  {7, 11, 14}},     /* C4 E4 G4 */
    {"Dm", "ii", {9, 12, 16}},     /* D4 F4 A4 */
    {"F",  "IV", {0, 4, 7}},       /* F3 A3 C4 */
    {"G",  "V",  {2, 6, 9}},       /* G3 B3 D4 */
    {"Am", "vi", {4, 7, 11}},      /* A3 C4 E4 */
};
static const uint8_t PROG[5][4] = {{0, 2, 3, 0}, {0, 3, 4, 2}, {0, 4, 2, 3}, {4, 2, 0, 3}, {1, 3, 0, 0}};
static const char *const NOTE[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const uint8_t FINGER[3] = {1, 3, 5};

typedef struct { const char *name; uint32_t uid; const char *preset; uint8_t level; } Sound;
static const Sound SND[BC_SOUNDS] = {
    {"電鋼琴", K_UID('e', 'p', 'n', 'o'), "Mellow", 92},
    {"亮電鋼琴", K_UID('e', 'p', 'n', 'o'), "Bright", 94},
    {"爵士風琴", K_UID('K', 'O', 'G', 'N'), "Jazz", 74},
    {"教堂風琴", K_UID('K', 'O', 'G', 'N'), "Church", 70},
    {"弦樂", K_UID('k', 'e', 'n', 's'), "Strings", 70},
    {"柔和合成", K_UID('K', 'A', 'N', 'L'), "Soft Pad", 72},
    {"玻璃鐘", K_UID('K', 'P', 'H', 'S'), "Glass", 76},
    {"合成鍵盤", K_UID('K', 'A', 'N', 'L'), "Poly Keys", 80},
};

static const Chord *chord_at(int prog, int bar) { return &CH[PROG[prog][bar & 3]]; }
static uint32_t mask_of(const Chord *c) { return 1u << c->key[0] | 1u << c->key[1] | 1u << c->key[2]; }
uint32_t bc_chord_mask(int prog, int bar) { return mask_of(chord_at(prog, bar)); }
const char *bc_chord_name(int prog, int bar) { return chord_at(prog, bar)->name; }
const char *bc_sound_name(int i) { return SND[i].name; }

/* A bar as steps. Block: a chord at each hit. Roll: a note a beat (or two a beat), root third fifth third; a two-beat bar always
 * takes two a beat, or the fifth would never be heard. */
static int roll_fast(const BcApp *b) { return b->hits > 0 || b->beats == 2; }
int bc_steps(const BcApp *b)
{
    if (b->style == BC_ROLL) return b->beats * (roll_fast(b) ? 2 : 1);
    return b->hits == 0 ? 1 : b->hits == 1 ? 2 : b->beats;
}
static uint32_t step_half(const BcApp *b, int s)      /* when step s starts, in half beats */
{
    if (b->style == BC_ROLL) return (uint32_t)(roll_fast(b) ? s : 2 * s);
    if (b->hits == 1) return s ? (uint32_t)(b->beats == 2 ? 2 : 4) : 0u;   /* 2 beats: on 2; 3 and 4: on 3 */
    return (uint32_t)(2 * s);
}
static uint32_t step_mask_at(const BcApp *b, int bar, int s)
{
    const Chord *c = chord_at(b->prog, bar);
    static const uint8_t UPDOWN[4] = {0, 1, 2, 1};
    if (b->style == BC_BLOCK) return mask_of(c);
    return 1u << c->key[bc_steps(b) % 4 == 0 ? UPDOWN[s & 3] : s % 3];
}
uint32_t bc_step_mask(const BcApp *b) { return step_mask_at(b, b->bar, b->step); }

/* ---- notes out ---- */
static void put(BcApp *b, int track, int key, int vel)
{
    BcNote *n = &b->q[b->qw & 63u];
    if ((uint8_t)(b->qw - b->qr) >= 64u) return;
    n->track = (uint8_t)track; n->note = (uint8_t)(BC_LOW + key); n->vel = (uint8_t)vel;
    b->qw++;
}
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

/* ---- the run ---- */
static void rewind_all(BcApp *b)
{
    demo_set(b, 0, 0);
    b->bar = b->step = b->done = 0;
    b->fresh = 0; b->acc = 0; b->half = 0;
    b->wrong = -1; b->misses = b->last_misses = 0; b->rounds = 0;
    b->audition_off = 0;
    b->dirty = 1;
}
static void listen_strike(BcApp *b)      /* the step that starts at this half beat, if one does; a short rest before the next strike */
{
    const int n = bc_steps(b);
    int s;
    for (s = 0; s < n; s++)
        if (step_half(b, s) == b->half) { b->step = (uint8_t)s; demo_set(b, step_mask_at(b, b->bar, s), 1); return; }
}
void bc_init(BcApp *b)
{
    memset(b, 0, sizeof *b);
    b->mode = BC_LISTEN; b->style = BC_BLOCK; b->beats = 4; b->bpm = 70; b->volume = 80; b->wrong = -1;
    b->battery = -1; b->sound_dirty = 1; b->dirty = 1;
}
static void player_off(BcApp *b)
{
    int i;
    for (i = 0; i < BC_KEYS; i++) if (b->sounding >> i & 1u) put(b, BC_TRK_PLAYER, i, 0);
    b->sounding = 0;
}
static void step_next(BcApp *b)          /* practice: on to the next step; the last of the fourth bar ends a round */
{
    const uint32_t was = bc_step_mask(b);
    b->done = 0;
    if (++b->step >= bc_steps(b)) {
        b->step = 0;
        if (++b->bar >= 4) { b->bar = 0; b->rounds++; b->last_misses = b->misses; b->misses = 0; }
    }
    /* a new chord may keep the fingers it shares with the last one; the same again must be struck anew */
    b->fresh = b->style == BC_BLOCK && bc_step_mask(b) != was ? b->held & b->sounding : 0;
    b->dirty = 1;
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
    if (b->mode != BC_PRACTICE) return;                      /* listening: no key is lit to play, none sounds */
    want = bc_step_mask(b);
    if (!(want & m)) {                                       /* not lit: silent, and said so */
        if (!b->done) { b->wrong = (int8_t)key; b->wrong_ms = ms; b->misses++; }
        return;
    }
    if (!(b->sounding & m)) { put(b, BC_TRK_PLAYER, key, 100); b->sounding |= m; }
    b->fresh |= m;
    b->wrong = -1;
    if (!b->done && (b->fresh & want) == want) {
        b->good_ms = ms ? ms : 1u;
        if (b->style == BC_ROLL) step_next(b);
        else b->done = 1;                                    /* the next one lights as a finger lifts */
    }
}
void bc_button(BcApp *b, int button, uint32_t ms)
{
    (void)ms;
    switch (button) {
    case BC_BTN_PLAY:
        if (b->mode == BC_LISTEN) {
            const int on = !b->playing;
            rewind_all(b);
            b->playing = (uint8_t)on;
            if (on) listen_strike(b);
        } else { player_off(b); rewind_all(b); }             /* practice waits for the player: PLAY starts over */
        break;
    case BC_BTN_HOME:
        player_off(b); rewind_all(b); b->playing = 0;
        b->mode = b->mode == BC_LISTEN ? BC_PRACTICE : BC_LISTEN;
        break;
    case BC_BTN_EDIT:
        player_off(b); rewind_all(b);
        b->style = b->style == BC_ROLL ? BC_BLOCK : BC_ROLL;
        if (b->playing) listen_strike(b);
        break;
    default: return;
    }
    b->dirty = 1;
}
static int lim(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
void bc_turn(BcApp *b, int enc, int d, uint32_t ms)
{
    int restart = 0, v;
    if (!d) return;
    switch (enc) {
    case BC_K1: v = lim(b->prog + (d > 0 ? 1 : -1), 0, 4); restart = v != b->prog; b->prog = (uint8_t)v; break;
    case BC_K2: b->bpm = (uint16_t)lim(b->bpm + (d > 1 || d < -1 ? d * 3 : d), 40, 160); break;
    case BC_K3: v = lim(b->beats + (d > 0 ? 1 : -1), 2, 4); restart = v != b->beats; b->beats = (uint8_t)v; break;
    case BC_K4: v = lim((b->style == BC_ROLL && b->hits ? 1 : b->hits) + (d > 0 ? 1 : -1), 0, b->style == BC_ROLL ? 1 : 2);
        restart = v != b->hits; b->hits = (uint8_t)v; break;
    case BC_SOUND:
        v = lim(b->sound + (d > 0 ? 1 : -1), 0, BC_SOUNDS - 1);
        if (v == b->sound) return;
        player_off(b); demo_set(b, 0, 0);
        b->sound = (uint8_t)v; b->sound_dirty = 1;
        if (!b->playing) b->audition_off = ms + 60u;         /* a taste of it, once it is set (bc_tick) */
        break;
    case BC_VOLUME: b->volume = (uint8_t)lim(b->volume + d * 5, 0, 100); b->sound_dirty = 1; break;
    default: return;
    }
    if (restart) { player_off(b); rewind_all(b); if (b->playing) listen_strike(b); }
    b->dirty = 1;
}
void bc_tick(BcApp *b, uint32_t ms)
{
    uint32_t dt = ms - b->last_ms;
    b->last_ms = ms;
    if (dt > 500u) dt = 500u;                                /* (after a stall: go on, do not race) */
    if (b->wrong >= 0 && ms - b->wrong_ms > 1200u) { b->wrong = -1; b->dirty = 1; }
    if (b->good_ms && ms - b->good_ms > 700u) { b->good_ms = 0; b->dirty = 1; }
    if (b->audition_off && (int32_t)(ms - b->audition_off) >= 0) {
        if (b->demo) { demo_set(b, 0, 0); b->audition_off = 0; }
        else { demo_set(b, bc_chord_mask(b->prog, b->bar), 0); b->audition_off = ms + 700u; }
    }
    if (!b->playing) return;
    b->acc += dt * b->bpm;                                   /* half a beat: 30000 */
    while (b->acc >= 30000u) {
        b->acc -= 30000u;
        if (++b->half >= 2u * b->beats) {
            b->half = 0;
            if (++b->bar >= 4) { b->bar = 0; b->rounds++; }
        }
        listen_strike(b);
        b->dirty = 1;
    }
}
uint32_t bc_due(const BcApp *b) { return b->playing ? (30000u - b->acc) / b->bpm : 100000u; }

/* ---- the lights ---- */
int bc_led_key(const BcApp *b, int key)
{
    const uint32_t m = 1u << key, chord = bc_chord_mask(b->prog, b->bar);
    if (b->mode == BC_LISTEN) {
        if (b->demo & m) return BC_FULL;
        return b->playing && (chord & m) ? BC_DIM : 0;
    }
    if (b->demo & m) return BC_FULL;
    if (b->done) {                                           /* right: these stay lit; the next chord shows dimly */
        if (bc_step_mask(b) & m) return BC_FULL;
        if (b->step + 1 >= bc_steps(b) && (bc_chord_mask(b->prog, (b->bar + 1) & 3) & m)) return BC_DIM;
        return 0;
    }
    if (bc_step_mask(b) & m) return BC_FULL;
    return b->style == BC_ROLL && (chord & m) ? BC_DIM : 0;
}
int bc_led_button(const BcApp *b, int button)
{
    if (button == BC_BTN_PLAY) return b->playing ? ((b->half & 1u) ? BC_DIM : BC_FULL) : BC_DIM;
    if (button == BC_BTN_HOME) return b->mode == BC_PRACTICE ? BC_FULL : BC_DIM;
    if (button == BC_BTN_EDIT) return b->style == BC_ROLL ? BC_FULL : BC_DIM;
    return 0;
}

/* ---- the sound on the two tracks ---- */
void bc_apply_sound(BcApp *b, KApp *app)
{
    const Sound *s = &SND[b->sound];
    int e, n, t;
    static int8_t last = -1;
    if (!b->sound_dirty) return;
    b->sound_dirty = 0;
    if (last != b->sound) {
        last = (int8_t)b->sound;
        for (e = 0; e < k_engine_count(); e++) if (k_engine_uid(e) == s->uid) break;
        if (e < k_engine_count())
            for (t = 0; t < 2; t++) {
                k_track_engine(app, t, e);
                for (n = 0; n < k_factory_count(s->uid); n++)
                    if (!strcmp(k_factory_name(s->uid, n), s->preset)) { k_factory_apply(app, t, n); break; }
            }
    }
    app->params[BC_TRK_PLAYER][K_PAGE_MIXER][0] = s->level;
    app->params[BC_TRK_DEMO][K_PAGE_MIXER][0] = (int16_t)(b->volume ? s->level - (100 - b->volume) / 4 : 0);   /* (the fader's curve is steep: 80 is a little under the player's) */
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
    const uint32_t step = bc_step_mask(b);
    int k, w = 0, f;
    for (k = 0; k < BC_KEYS; k++) {
        const int lv = bc_led_key(b, k), good = b->mode == BC_PRACTICE && (b->sounding >> k & 1u) && (step >> k & 1u);
        const int bad = b->wrong == k;
        const uint32_t col = bad ? COL_BAD : good ? COL_GOOD : lv == BC_FULL ? COL_FULL : lv ? COL_DIM : is_black(k) ? 0xFF000000u : COL_WHITE;
        if (is_black(k)) continue;
        g_rrect(c, x + w * 14, y, 13, h, 2, col);
        if (lv || bad || good) text(c, &BCF_XS, x + w * 14 + 7, y + h - 15, note_name(k), COL_INK, 0);
        for (f = 0; f < 3; f++)
            if (ch->key[f] == k && (lv || good)) { char t[4]; num(t, FINGER[f]); text(c, &BCF_XS, x + w * 14 + 7, y + h + 1, t, lv == BC_FULL ? COL_FULL : COL_GREY, 0); }
        w++;
    }
    for (k = 0, w = 0; k < BC_KEYS; k++) {
        if (!is_black(k)) { w++; continue; }
        g_fill(c, x + w * 14 - 5, y, 9, h * 58 / 100, b->wrong == k ? COL_BAD : 0xFF18181Au);
    }
}
static void setting(GCanvas *c, int i, const char *label, const char *value)
{
    text(c, &BCF_XS, 30 + 60 * i, 209, label, COL_GREY, 0);
    text(c, &BCF_S, 30 + 60 * i, 221, value, COL_TEXT, 0);
}
void bc_draw(const BcApp *b, GCanvas *c, uint32_t ms)
{
    const Chord *ch = chord_at(b->prog, b->bar), *nx;
    const int last_step = b->step + 1 >= bc_steps(b);
    char t[48], *o;
    int i, x;
    (void)ms;
    nx = chord_at(b->prog, (b->bar + 1) & 3);
    g_fill(c, 0, 0, c->w, c->h, COL_BG);
    /* the top line */
    x = text(c, &BCF_S, 8, 3, b->mode == BC_LISTEN ? "聽" : "跟練", COL_TEAL, -1);
    text(c, &BCF_S, x + 8, 3, b->style == BC_ROLL ? "輪奏" : "同時按", COL_TEXT, -1);
    x = 232;
    if (b->battery >= 0) {
        g_rrect_frame(c, 212, 6, 18, 10, 2, COL_GREY, COL_BG); g_fill(c, 230, 9, 2, 4, COL_GREY);
        g_fill(c, 214, 8, lim(b->battery, 0, 4) * 14 / 4, 6, b->charging ? COL_GOOD : b->battery < 2 ? COL_BAD : COL_GREY);
        x = 206;
    }
    text(c, &BCF_S, x, 3, SND[b->sound].name, COL_GREY, 1);
    /* the chord in hand, the next */
    text(c, &BCF_L, 8, 22, ch->name, COL_TEXT, -1);
    text(c, &BCF_XS, 232, 28, "下一個", COL_GREY, 1);
    text(c, &BCF_M, 232, 41, nx->name, COL_TEXT, 1);
    o = add(t, ch->roman); add(o, " 級"); text(c, &BCF_S, 118, 30, t, COL_GREY, -1);
    /* what to do */
    if (b->mode == BC_LISTEN) text(c, &BCF_S, 8, 86, b->playing ? "請看燈號，聽和弦" : "按 PLAY 開始聽", COL_TEAL, -1);
    else if (b->wrong >= 0) { o = add(t, "不是 "); o = add(o, note_name(b->wrong)); add(o, "，看亮的鍵"); text(c, &BCF_S, 8, 86, t, COL_BAD, -1); }
    else if (b->done) text(c, &BCF_S, 8, 86, last_step ? "對了！放開換下一個" : "對了！放開再按一次", COL_GOOD, -1);
    else {
        o = add(t, "請按 ");
        for (i = 0; i < 3; i++) if (bc_step_mask(b) >> ch->key[i] & 1u) { o = add(o, note_name(ch->key[i])); *o++ = ' '; *o = 0; }
        if (b->style == BC_ROLL) for (i = 0; i < 3; i++) if (bc_step_mask(b) >> ch->key[i] & 1u) { o = num(o, FINGER[i]); add(o, " 指"); }
        text(c, &BCF_S, 8, 86, t, COL_FULL, -1);
    }
    /* beats while listening, strikes while practising */
    {   const int n = b->mode == BC_LISTEN ? b->beats : bc_steps(b), at = b->mode == BC_LISTEN ? (int)(b->half / 2u) : b->step;
        for (i = 0; i < n; i++) {
            const int on = b->mode == BC_LISTEN ? b->playing && i <= at : i < at || (i == at && b->done);
            g_rrect(c, 232 - 11 * (n - i) + 3, 74, 8, 8, 4, on ? COL_TEAL : i == at && b->mode == BC_PRACTICE ? COL_FULL : 0xFF484850u);
        }
    }
    /* the four bars */
    for (i = 0; i < 4; i++) {
        const int on = i == b->bar;
        g_rrect(c, 8 + 57 * i, 108, 53, 25, 5, on ? COL_TEAL_BOX : COL_BOX);
        text(c, &BCF_S, 8 + 57 * i + 26, 111, bc_chord_name(b->prog, i), on ? 0xFFC8F5E4u : COL_GREY, 0);
    }
    draw_keys(b, c, 8, 139, 46);
    if (b->mode == BC_PRACTICE && b->rounds) {
        o = add(t, "完成 "); o = num(o, b->rounds); add(o, " 輪"); text(c, &BCF_XS, 118, 52, t, COL_TEAL, -1);
        o = add(t, "上輪按錯 "); num(o, b->last_misses); text(c, &BCF_XS, 118, 67, t, COL_GREY, -1);
    }
    /* K1..K4 */
    g_fill(c, 0, 207, 240, 33, 0xFF1C1C20u);
    num(t, b->prog + 1u); setting(c, 0, "進行", t);
    num(t, b->bpm); setting(c, 1, "速度", t);
    o = num(t, b->beats); add(o, " 拍"); setting(c, 2, "拍數", t);
    if (b->style == BC_ROLL) setting(c, 3, "每拍", roll_fast(b) ? "2 音" : "1 音");
    else setting(c, 3, "每小節", b->hits == 0 ? "1 次" : b->hits == 1 ? "2 次" : "每拍");
}
