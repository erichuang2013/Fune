/* SPDX-License-Identifier: MPL-2.0 */
/* The chord practice, played without hardware: what sounds, what lights, what counts as right. */
#include "chords.h"
#include "kreisel_engine.h"
#include <stdio.h>
#include <string.h>
void fm1_official_plugins(void);
static int fails, checks;
#define OK(x) do { checks++; if (!(x)) { fails++; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
static int on[2][128];
static void drain(BcApp *b) { BcNote n; while (bc_take_note(b, &n)) { if (n.vel) on[n.track][n.note]++; else on[n.track][n.note]--; OK(on[n.track][n.note] >= 0 && on[n.track][n.note] <= 1); } }
static int count(int t) { int i, c = 0; for (i = 0; i < 128; i++) c += on[t][i]; return c; }
static void reset(BcApp *b) { memset(on, 0, sizeof on); bc_init(b); }
int main(void)
{
    static const char *const WANT[5][4] = {{"C","F","G","C"},{"C","G","Am","F"},{"C","Am","F","G"},{"Am","F","C","G"},{"Dm","G","C","C"}};
    static const int PCS[5][3] = {{0,4,7},{2,5,9},{5,9,0},{7,11,2},{9,0,4}}; static const char *const NM[5] = {"C","Dm","F","G","Am"};
    static KApp app; BcApp b; int p, i, j, k; uint32_t ms;
    /* chords: right notes, white keys, root lowest */
    for (p = 0; p < 5; p++) for (i = 0; i < 4; i++) {
        const uint32_t m = bc_chord_mask(p, i); int n = 0;
        OK(!strcmp(bc_chord_name(p, i), WANT[p][i]));
        for (j = 0; j < 5; j++) if (!strcmp(NM[j], WANT[p][i])) break;
        for (k = 0; k < 27; k++) if (m >> k & 1) { OK((53 + k) % 12 == PCS[j][n]); n++; }
        OK(n == 3);
    }
    /* listening: every progression, style, beats and count; bar length, strikes, all let go at the stop */
    for (p = 0; p < 5; p++) for (i = 0; i < 2; i++) for (j = 2; j <= 4; j++) for (k = 0; k < 3; k++) {
        int strikes = 0, f; uint32_t was = 0; uint8_t rounds;
        if (i == BC_ROLL && k == 2) continue;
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
    reset(&b); bc_button(&b, BC_BTN_HOME, 0); OK(b.mode == BC_PRACTICE);
    for (p = 0; p < 5; p++) for (k = 0; k < 3; k++) {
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
    /* practice, roll: one key at a time, in order */
    b.prog = 0; bc_button(&b, BC_BTN_EDIT, 0); OK(b.style == BC_ROLL);
    for (i = 0; i < 4 * bc_steps(&b); i++) { int f, n = 0, key = -1; for (f = 0; f < 27; f++) if (bc_led_key(&b, f) == BC_FULL) { n++; key = f; } OK(n == 1);
        bc_key(&b, key, 1, 1); drain(&b); OK(count(0) == 1); bc_key(&b, key, 0, 2); drain(&b); }
    OK(b.rounds == 1 && b.last_misses == 0);
    /* a key held through a mode change is let go; knobs stay in range */
    bc_key(&b, 7, 1, 1); bc_button(&b, BC_BTN_HOME, 2); drain(&b); OK(count(0) == 0); bc_key(&b, 7, 0, 3); drain(&b); OK(count(0) == 0);
    for (i = 0; i < 200; i++) for (k = 0; k < 6; k++) { bc_turn(&b, k, i < 100 ? 1 : -1, 0); drain(&b); OK(b.prog < 5 && b.bpm >= 40 && b.bpm <= 160 && b.beats >= 2 && b.beats <= 4 && b.hits < 3 && b.sound < BC_SOUNDS && b.volume <= 100); }
    /* every sound exists: its engine and its preset */
    k_init(&app); fm1_official_plugins();
    for (i = 0; i < BC_SOUNDS; i++) { b.sound = i; b.sound_dirty = 1; bc_apply_sound(&b, &app); OK(app.factory[0] >= 0 && app.factory[1] >= 0); OK(app.sound[0] == app.sound[1]); if (app.factory[0] < 0) printf("sound %d missing\n", i); }
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
