/* SPDX-License-Identifier: MPL-2.0 */
/* The chord practice, played without hardware: what sounds, what lights, what counts as right. */
#include "chords.h"
#include "kreisel_engine.h"
#include "bc_store.h"
#include <stdio.h>
#include <string.h>
void fm1_official_plugins(void);
static int fails, checks, clicks;
#define OK(x) do { checks++; if (!(x)) { fails++; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
static int on[4][128];
static void drain(BcApp *b) { BcNote n; while (bc_take_note(b, &n)) { if (n.vel) on[n.track][n.note]++; else on[n.track][n.note]--; if (n.track == BC_TRK_CLICK) { clicks += n.vel > 0; } OK(on[n.track][n.note] >= 0 && on[n.track][n.note] <= 1); } }
static int count(int t) { int i, c = 0; for (i = 0; i < 128; i++) c += on[t][i]; return c; }
static void mode(BcApp *b, int m) { int i; bc_button(b, BC_BTN_HOME, 1); for (i = 0; i < 4; i++) bc_turn(b, BC_SELECT, -1, 1); for (i = 0; i < m; i++) bc_turn(b, BC_SELECT, 1, 1); bc_button(b, BC_BTN_HOME, 1); OK(b->mode == m && !b->menu && !b->playing); }
static uint8_t fl[4096]; static int erases, cut = -1;
static int f_read(uint32_t o, void *p, uint32_t n) { memcpy(p, fl + o, n); return 0; }
static int f_erase(void) { memset(fl, 0xFF, 4096); erases++; return 0; }
static int f_prog(uint32_t o, const void *p, uint32_t n) { uint32_t i; OK(o + n <= 0xF00); for (i = 0; i < n; i++) { if (cut >= 0 && (int)i >= cut) return -1; OK(fl[o + i] == 0xFF); fl[o + i] = ((const uint8_t *)p)[i]; } return 0; }
/* a player with the beat, off by `off` ms, who leaves out every skip-th step: returns bars right in the last round */
static int play_beat(BcApp *b, int prog, int style, int beats, int hits, int bpm, int off, int skip)
{
    uint32_t t, down[27] = {0}; int k, i, n = 0, steps, last = -1; double at[128]; uint32_t mk[128];
    b->prog = prog; b->style = style; b->beats = beats; b->hits = hits; b->bpm = bpm; b->follow = 1; b->playing = 0;
    bc_tick(b, 1000); bc_button(b, BC_BTN_PLAY, 1000); drain(b); steps = bc_steps(b);
    for (i = 0; i < 4 * steps; i++) {        /* where each step should be, worked out here on its own */
        static const double RH[3][4] = {{0, 1, 1.5}, {0, 1.5, 2}, {0, 1.5, 2, 3}};
        const int s = i % steps; double beat = style == BC_ROLL ? s * (steps == beats ? 1 : .5) : hits == 0 ? 0 : hits == 1 ? (s ? (beats == 2 ? 1 : 2) : 0) : hits == 2 ? s : RH[beats - 2][s];
        at[i] = 1000 + (beats * (1 + i / steps) + beat) * 60000. / bpm + off; mk[i] = bc_chord_mask(prog, i / steps);
        if (style == BC_ROLL) { static const int UD[4] = {0, 1, 2, 1}; int w = steps % 4 == 0 ? UD[s % 4] : s % 3, q = 0; for (k = 0; k < 27; k++) if (mk[i] >> k & 1 && q++ == w) { mk[i] = 1u << k; break; } }
    }
    for (t = 1001; t < 1000 + (uint32_t)(5 * beats * 60000. / bpm) + 40; t++) {
        bc_tick(b, t);
        for (k = 0; k < 27; k++) if (down[k] && t >= down[k]) { bc_key(b, k, 0, t); down[k] = 0; }
        while (n < 4 * steps && t >= at[n]) { if (!skip || n % skip) for (k = 0; k < 27; k++) if (mk[n] >> k & 1) { if (down[k]) bc_key(b, k, 0, t); bc_key(b, k, 1, t); down[k] = t + 60; } n++; }
        drain(b);
        if (b->rounds) last = b->last_good;
    }
    for (k = 0; k < 27; k++) bc_key(b, k, 0, t);
    bc_button(b, BC_BTN_PLAY, t); drain(b); OK(count(0) == 0 && count(1) == 0 && count(2) == 0 && count(3) == 0);
    return last;
}
static void reset(BcApp *b) { memset(on, 0, sizeof on); bc_init(b); }
int main(void)
{
    static const char *const WANT[BC_PROGS][4] = {{"C","F","G","C"},{"C","G","Am","F"},{"C","Am","F","G"},{"Am","F","C","G"},{"Dm","G","C","C"},{"C","Am","Dm","G"},{"F","G","Em","Am"},{"C","Em","F","G"},{"C","F","Am","G"},{"Am","G","F","G"}};
    static const int PCS[6][3] = {{0,4,7},{2,5,9},{5,9,0},{7,11,2},{9,0,4},{4,7,11}}; static const char *const NM[6] = {"C","Dm","F","G","Am","Em"};
    static KApp app; BcApp b; int p, i, j, k; uint32_t ms;
    /* chords: right notes, white keys, root lowest */
    for (p = 0; p < BC_PROGS; p++) for (i = 0; i < 4; i++) {
        const uint32_t m = bc_chord_mask(p, i); int n = 0;
        OK(!strcmp(bc_chord_name(p, i), WANT[p][i]));
        for (j = 0; j < 6; j++) if (!strcmp(NM[j], WANT[p][i])) break;
        for (k = 0; k < 27; k++) if (m >> k & 1) { OK((53 + k) % 12 == PCS[j][n]); n++; }
        OK(n == 3);
    }
    /* listening: every progression, style, beats and count; bar length, strikes, all let go at the stop */
    for (p = 0; p < BC_PROGS; p++) for (i = 0; i < 2; i++) for (j = 2; j <= 4; j++) for (k = 0; k < 4; k++) {
        int strikes = 0, f; uint32_t was = 0; uint8_t rounds;
        if (i == BC_ROLL && k >= 2) continue;
        reset(&b); b.prog = p; b.style = i; b.beats = j; b.hits = k; b.bpm = 120;
        bc_tick(&b, 1000); bc_button(&b, BC_BTN_PLAY, 1000);
        for (ms = 1000; ms < 1000 + 4u * j * 500u; ms++) {   /* 120 BPM: a beat 500 ms; four bars */
            BcNote n; uint32_t lit = 0; int any = 0;
            bc_tick(&b, ms);
            while (bc_take_note(&b, &n)) { if (n.vel) { any = 1; on[n.track][n.note]++; } else on[n.track][n.note]--; }
            strikes += any;
            OK(b.bar == (ms - 1000) / (j * 500u));
            for (f = 0; f < 27; f++) if (bc_led_key(&b, f) == BC_FULL) lit |= 1u << f;
            for (f = 0; f < 27; f++) OK((lit >> f & 1) == (uint32_t)on[1][53 + f]);    /* lit is what sounds */
            OK(!(lit & ~bc_chord_mask(p, b.bar))); was |= lit;
        }
        OK(strikes == 4 * bc_steps(&b)); rounds = b.rounds; (void)rounds;
        for (f = 0; f < 4; f++) OK((was & bc_chord_mask(p, f)) == bc_chord_mask(p, f));   /* the roll reaches the whole chord */
        OK(count(0) == 0);
        bc_button(&b, BC_BTN_PLAY, ms); drain(&b); OK(count(1) == 0 && !b.playing);
    }
    /* practice, block: the lit keys right on; unlit silent; counted */
    reset(&b); mode(&b, BC_PRACTICE);
    for (p = 0; p < BC_PROGS; p++) for (k = 0; k < 4; k++) {
        int bar, s; b.style = BC_BLOCK; b.hits = k; b.prog = p; bc_button(&b, BC_BTN_PLAY, 0); drain(&b);
        for (bar = 0; bar < 4; bar++) for (s = 0; s < bc_steps(&b); s++) {
            const uint32_t m = bc_chord_mask(p, bar); int f, bad = -1;
            OK(b.bar == bar && b.step == s);
            for (f = 0; f < 27; f++) OK((bc_led_key(&b, f) == BC_FULL) == (int)(m >> f & 1));
            for (f = 0; f < 27; f++) if (!(m >> f & 1)) { bad = f; bc_key(&b, f, 1, 5); drain(&b); OK(count(0) == 0); OK(b.wrong == f); bc_key(&b, f, 0, 6); if (f > 8) break; }
            (void)bad;
            for (f = 0; f < 27; f++) if (m >> f & 1) { OK(!b.done); bc_key(&b, f, 1, 10); }
            drain(&b); OK(count(0) == 3 && b.done);
            for (f = 0; f < 27; f++) if (m >> f & 1) bc_key(&b, f, 0, 20);
            drain(&b); OK(count(0) == 0);
        }
        OK(b.rounds == 1 && b.last_misses > 0);
    }
    /* shared fingers may stay: C (C4 E4 G4) -> Am (A3 C4 E4) */
    b.prog = 2; b.hits = 0; bc_button(&b, BC_BTN_PLAY, 0); drain(&b);
    bc_key(&b, 7, 1, 1); bc_key(&b, 11, 1, 1); bc_key(&b, 14, 1, 1); OK(b.done);
    bc_key(&b, 14, 0, 2); OK(b.bar == 1 && !b.done); bc_key(&b, 4, 1, 3); OK(b.done); drain(&b); OK(count(0) == 3);
    /* the same chord again must be struck anew: Dm G C C */
    b.prog = 4; for (i = 0; i < 27; i++) bc_key(&b, i, 0, 4); bc_button(&b, BC_BTN_PLAY, 0);
    b.bar = 2; bc_key(&b, 7, 1, 1); bc_key(&b, 11, 1, 1); bc_key(&b, 14, 1, 1); bc_key(&b, 14, 0, 2); OK(b.bar == 3); bc_key(&b, 14, 1, 3); OK(!b.done);
    bc_key(&b, 7, 0, 4); bc_key(&b, 7, 1, 4); bc_key(&b, 11, 0, 4); bc_key(&b, 11, 1, 5); OK(b.done);
    for (i = 0; i < 27; i++) bc_key(&b, i, 0, 6); drain(&b); OK(count(0) == 0);
    b.hits = 0;
    /* practice, roll: one key at a time, in order */
    b.prog = 0; bc_button(&b, BC_BTN_EDIT, 0); OK(b.style == BC_ROLL);
    for (i = 0; i < 4 * bc_steps(&b); i++) { int f, n = 0, key = -1; for (f = 0; f < 27; f++) if (bc_led_key(&b, f) == BC_FULL) { n++; key = f; } OK(n == 1);
        bc_key(&b, key, 1, 1); drain(&b); OK(count(0) == 1); bc_key(&b, key, 0, 2); drain(&b); }
    OK(b.rounds == 1 && b.last_misses == 0);
    /* a key held through a mode change is let go; knobs stay in range */
    bc_key(&b, 7, 1, 1); bc_button(&b, BC_BTN_HOME, 2); drain(&b); OK(count(0) == 0); bc_button(&b, BC_BTN_HOME, 2); bc_key(&b, 7, 0, 3); drain(&b); OK(count(0) == 0);
    for (i = 0; i < 200; i++) for (k = 0; k < 6; k++) { bc_turn(&b, k, i < 100 ? 1 : -1, 0); drain(&b); OK(b.prog < BC_PROGS && b.bpm >= 40 && b.bpm <= 160 && b.beats >= 2 && b.beats <= 4 && b.hits < 4 && b.sound < BC_SOUNDS && b.volume <= 100); }
    /* with the beat: a true player gets every bar, a late or early one none, a gap costs its bars; clicks each beat */
    reset(&b); b.mode = BC_PRACTICE;
    for (p = 0; p < BC_PROGS; p++) for (i = 0; i < 2; i++) for (j = 2; j <= 4; j++) for (k = 0; k < 4; k++) {
        if (i == BC_ROLL && k >= 2) continue;
        clicks = 0; OK(play_beat(&b, p, i, j, k, 80, 0, 0) == 4); OK(clicks == 5 * j + 1);
        OK(play_beat(&b, p, i, j, k, 80, 100, 0) == 4); OK(play_beat(&b, p, i, j, k, 80, -100, 0) == 4 - 0);
        OK(play_beat(&b, p, i, j, k, 160, 0, 0) == 4); OK(play_beat(&b, p, i, j, k, 40, 0, 0) == 4);
    }
    OK(play_beat(&b, 0, BC_BLOCK, 4, 0, 80, 300, 0) == 0); OK(play_beat(&b, 0, BC_BLOCK, 4, 0, 80, -300, 0) == 0);
    OK(play_beat(&b, 0, BC_BLOCK, 4, 0, 80, 0, 4) == 3); OK(play_beat(&b, 0, BC_BLOCK, 4, 2, 80, 0, 100) == 3); OK(play_beat(&b, 0, BC_BLOCK, 4, 0, 80, 0, 1) == 0);
    /* free play: chord notes full, the scale dim, the rest dark and silent; the chords go round by themselves */
    for (p = 0; p < BC_PROGS; p++) for (i = 0; i < 2; i++) {
        reset(&b); mode(&b, BC_FREE); b.prog = p; b.bpm = 120; if (i) bc_button(&b, BC_BTN_EDIT, 1); OK(b.seven == i);
        bc_tick(&b, 1000); bc_button(&b, BC_BTN_PLAY, 1000);
        for (ms = 1000; ms < 9000; ms += 50) {
            const uint32_t m = bc_chord_mask(p, (ms - 1000) / 2000); int pcs = 0, f;
            bc_tick(&b, ms); drain(&b); OK(count(1) == 3 && count(2) == 1);
            for (f = 0; f < 27; f++) if (m >> f & 1) pcs |= 1 << (53 + f) % 12;
            for (f = 0; f < 27; f++) { const int pc = (53 + f) % 12, chord = pcs >> pc & 1, sc = (i ? 0xAB5 : 0x295) >> pc & 1, was = count(0);
                OK(bc_led_key(&b, f) == (chord ? BC_FULL : sc ? BC_DIM : 0));
                bc_key(&b, f, 1, ms); drain(&b); OK(count(0) == was + (chord || sc)); bc_key(&b, f, 0, ms); drain(&b); OK(count(0) == was); }
        }
        bc_button(&b, BC_BTN_PLAY, ms); drain(&b); OK(!count(1) && !count(2));
    }
    /* the pieces: to the end, on to the next, every note let go, the bed silent, only the tune lit */
    reset(&b); mode(&b, BC_SONG);
    for (i = 0; i < BC_SONGS; i++) {
        uint32_t t0 = 1000, len = (uint32_t)(bc_song_ticks(i) * 5000. / b.song_bpm); const char *was = 0; int changes = 0; int most = 0, everlit = 0, struck = 0, f;
        OK(b.song == i); bc_tick(&b, t0); bc_button(&b, BC_BTN_PLAY, t0);
        for (ms = t0; ms < t0 + len; ms += 5) { BcNote n; int c; bc_tick(&b, ms); while (bc_take_note(&b, &n)) { on[n.track][n.note] += n.vel ? 1 : -1; struck += n.vel > 0; OK(on[n.track][n.note] == 0 || on[n.track][n.note] == 1); }
            c = count(1) + count(2); if (c > most) most = c; for (f = 0; f < 27; f++) everlit += bc_led_key(&b, f) == BC_FULL; if (!count(1)) for (f = 0; f < 27; f++) OK(bc_led_key(&b, f) != BC_FULL);
            {   int dim = 0; for (f = 0; f < 27; f++) dim += bc_led_key(&b, f) == BC_DIM; OK(dim <= 3); if (bc_song_chord(&b) != was) { was = bc_song_chord(&b); changes++; } } }
        OK(most <= 10 && most >= 2 && everlit > 50 && changes >= 8); bc_key(&b, 7, 1, ms); drain(&b); OK(!count(0)); bc_key(&b, 7, 0, ms);
        for (; ms < t0 + len + 60000 / b.song_bpm + 30 && b.song == i; ms += 5) { bc_tick(&b, ms); if (b.song == i) drain(&b); }
        OK(b.song == (i + 1) % BC_SONGS); bc_button(&b, BC_BTN_PLAY, ms); drain(&b); OK(!count(1) && !count(2)); printf("%s: %d notes, at most %d at once, %d chord changes\n", bc_song_name(i), struck, most, changes);
    }
    bc_turn(&b, BC_K4, 1, 0); OK(b.once); bc_tick(&b, 1000); bc_button(&b, BC_BTN_PLAY, 1000); for (ms = 1000; ms < 60000; ms += 20) { bc_tick(&b, ms); drain(&b); } OK(b.song == 0); bc_button(&b, BC_BTN_PLAY, ms); drain(&b);
    /* any button and knob in any order: nothing hangs, nothing leaves its range */
    {   uint32_t r = 1; reset(&b); ms = 1000;
        for (i = 0; i < 400000; i++) { r = r * 1664525u + 1013904223u; k = r >> 8 & 255; ms += r >> 27; bc_tick(&b, ms);
            if (k < 3) bc_button(&b, k, ms); else if (k < 10) bc_turn(&b, k - 3, (r >> 16 & 1) ? 1 : -1, ms); else if (k < 120) bc_key(&b, (r >> 17) % 27, r >> 16 & 1, ms);
            drain(&b); OK(b.bar < 4 && b.mode < 4 && b.song < 6 && b.step < 8 && b.prog < BC_PROGS); if (!(i & 63)) for (j = 0; j < 27; j++) (void)bc_led_key(&b, j); }
        for (j = 0; j < 27; j++) bc_key(&b, j, 0, ms);
        if (b.menu) bc_button(&b, BC_BTN_HOME, ms); if (b.playing) bc_button(&b, BC_BTN_PLAY, ms); b.audition_off = 0; drain(&b); bc_button(&b, BC_BTN_HOME, ms); drain(&b); OK(!count(0) && !count(1) && !count(2) && !count(3)); }
    /* what is remembered; the flash log */
    {   uint8_t c1[16], c2[16]; BcApp d; const BcStoreOps ops = {f_read, f_erase, f_prog};
        reset(&b); b.mode = 3; b.style = 0; b.prog = 4; b.beats = 3; b.hits = 3; b.sound = 5; b.volume = 35; b.follow = 1; b.seven = 1; b.song = 2; b.once = 1; b.bpm = 133;
        bc_config_get(&b, c1); bc_init(&d); bc_config_set(&d, c1); bc_config_get(&d, c2); OK(!memcmp(c1, c2, 16)); OK(d.mode == 3 && d.bpm == 133 && d.song == 2);
        memset(c2, 0xEE, 16); c2[0] = 1; bc_init(&d); bc_config_set(&d, c2); OK(d.mode == 0 && d.beats == 4 && d.bpm == 70 && d.sound == 0 && d.song == 0);
        memset(fl, 0xFF, 4096); OK(bcs_load(&ops, c2) == 1);
        for (i = 0; i < 300; i++) { c1[7] = i % 100; OK(bcs_save(&ops, c1) == 0); OK(bcs_load(&ops, c2) == 0 && !memcmp(c1, c2, 16)); }
        OK(erases == 2); k = erases; for (i = 0; i < 500; i++) OK(bcs_save(&ops, c1) == 0); OK(erases == k);     /* the same again: not written */
        for (i = 0; i < 32; i++) { uint8_t o[16]; memcpy(o, c1, 16); c1[7] = i + 1; cut = i; (void)bcs_save(&ops, c1); cut = -1; OK(bcs_load(&ops, c2) == 0 && (!memcmp(c2, o, 16) || !memcmp(c2, c1, 16))); OK(bcs_save(&ops, c1) == 0); OK(bcs_load(&ops, c2) == 0 && !memcmp(c2, c1, 16)); }   /* the power cut in a write */
        memset(fl, 0x5A, 4096); k = erases; OK(bcs_save(&ops, c1) == -2 && erases == k && fl[0] == 0x5A && bcs_load(&ops, c2) == -2);    /* someone else's: left alone */
        memset(fl, 0xFF, 4096); fl[3000] = 0; OK(bcs_save(&ops, c1) == -2); }
    /* every sound exists: its engine and its preset */
    k_init(&app); fm1_official_plugins();
    for (i = 0; i < BC_SOUNDS; i++) { b.sound = i; b.sound_dirty = 1; bc_apply_sound(&b, &app); OK(app.factory[0] >= 0 && app.factory[1] >= 0); OK(app.sound[0] == app.sound[1]); if (app.factory[0] < 0) printf("sound %d missing\n", i); }
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
