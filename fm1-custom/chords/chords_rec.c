/* SPDX-License-Identifier: MPL-2.0 */
/* The chord practice run offline: the screen, the key bed's lights and the sound to files. rec DIR demo | levels | shots */
#include "chords.h"
#include "kreisel_engine.h"
#include "kreisel_audio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
void fm1_official_plugins(void);
#define SPF 735
#define W 480
#define H 600
static KApp app; static KAudio au; static BcApp b; static GCanvas cv; static uint32_t ms = 1000; static int frame; static uint8_t fb[W*H*3];
static FILE *fv, *fa; static float peak; static double sum2; static long ns; static uint32_t hand;
static void px(int x, int y, int w, int h, uint32_t c) { int i, j; for (j = y; j < y + h; j++) for (i = x; i < x + w; i++) { uint8_t *p = &fb[(j*W+i)*3]; p[0] = c >> 16; p[1] = c >> 8; p[2] = c; } }
static int black(int k) { int p = (53 + k) % 12; return p == 1 || p == 3 || p == 6 || p == 8 || p == 10; }
static int solo = -1; static double hp2; static float hx[2][2], hy[2][2];    /* one track alone (a bit mask); the energy above about 300 Hz, as a small speaker gives */
static void sound(void)
{
    static float s[SPF*2]; BcNote n; int i;
    if (solo >= 0) b.sound_dirty = 1;
    bc_apply_sound(&b, &app); if (solo >= 0) for (i = 0; i < 4; i++) if (!(solo >> i & 1)) app.params[i][K_PAGE_MIXER][0] = 0;
    k_tick(&app, ms); k_audio_sync(&au, &app);
    while (bc_take_note(&b, &n)) k_audio_note(&au, n.track, n.note, n.vel, n.vel > 0);
    k_audio_render(&au, s, SPF);
    for (i = 0; i < SPF*2; i++) { float x = s[i]; int16_t y; if (fabsf(x) > peak) peak = fabsf(x); sum2 += x*x; ns++; { const int ch = i & 1; const float w0 = 2*3.14159265f*300/44100, al = sinf(w0)/1.41421f, c0 = cosf(w0), a0 = 1+al; const float yy = ((1+c0)/2*(x - 2*hx[ch][0] + hx[ch][1]) + 2*c0*hy[ch][0] - (1-al)*hy[ch][1])/a0; hx[ch][1] = hx[ch][0]; hx[ch][0] = x; hy[ch][1] = hy[ch][0]; hy[ch][0] = yy; hp2 += yy*yy; } x = x > 1 ? 1 : x < -1 ? -1 : x; y = (int16_t)(x*32767); if (fa) fwrite(&y, 2, 1, fa); }
}
static void run(int msec)
{
    int f, n = msec * 60 / 1000;
    for (f = 0; f < n; f++, frame++) {
        ms = 1000 + (uint32_t)((uint64_t)frame * 1000 / 60);
        bc_tick(&b, ms); sound();
        if (fv && frame % 2 == 0) {
            int x, y, k, w = 0; bc_draw(&b, &cv, ms);
            for (y = 0; y < 480; y++) for (x = 0; x < 480; x++) { uint32_t c = GPIX_RGB(cv.px[(y/2)*240 + x/2]); uint8_t *p = &fb[(y*W+x)*3]; p[0] = c >> 16; p[1] = c >> 8; p[2] = c; }
            px(0, 480, W, 120, 0x303034);
            for (k = 0; k < 27; k++) if (!black(k)) { int lv = bc_led_key(&b, k), dn = hand >> k & 1; px(2 + w*30, 492 + (dn ? 4 : 0), 27, 100 - (dn ? 4 : 0), lv == BC_FULL ? 0xFFA020 : lv ? 0x9A7040 : 0xD8D8DC); if (dn) px(10 + w*30, 572, 11, 11, 0x2060D0); w++; }
            for (k = 0, w = 0; k < 27; k++) { if (!black(k)) { w++; continue; } px(2 + w*30 - 11, 492, 19, 58, bc_led_key(&b, k) == BC_FULL ? 0xFFA020 : bc_led_key(&b, k) ? 0x9A7040 : 0x141416); }
            fwrite(fb, 1, sizeof fb, fv);
        }
    }
}
static void key(int k, int dn) { hand = dn ? hand | 1u << k : hand & ~(1u << k); bc_key(&b, k, dn, ms); }
static void play_lit(int hold, int gap)      /* the player: presses what is lit */
{
    uint32_t m = 0; int k; for (k = 0; k < 27; k++) if (bc_led_key(&b, k) == BC_FULL) m |= 1u << k;
    for (k = 0; k < 27; k++) if (m >> k & 1) key(k, 1);
    run(hold); for (k = 0; k < 27; k++) if (m >> k & 1) key(k, 0);
    run(gap);
}
static void mode(int m, int wait) { bc_button(&b, BC_BTN_HOME, ms); run(wait); while (b.menu_at != m) { bc_turn(&b, BC_SELECT, b.menu_at < m ? 1 : -1, ms); run(wait / 2); } bc_button(&b, BC_BTN_HOME, ms); run(wait); }
static uint32_t lit(void) { uint32_t m = 0; int k; for (k = 0; k < 27; k++) if (bc_led_key(&b, k) == BC_FULL) m |= 1u << k; return m; }
static void follow(int msec)                 /* a player who strikes as the keys light */
{
    int f, k, n = msec * 60 / 1000, st = -1; uint32_t up = 0;
    for (f = 0; f < n; f++) { const int id = b.count ? -1 : b.bar * 16 + b.step + b.rounds * 64;
        if (hand && ms >= up) for (k = 0; k < 27; k++) if (hand >> k & 1) key(k, 0);
        if (id != st && id >= 0) { const uint32_t m = lit(); for (k = 0; k < 27; k++) if (hand >> k & 1) key(k, 0); for (k = 0; k < 27; k++) if (m >> k & 1) key(k, 1); up = ms + 330; } st = id; run(17); }
    for (k = 0; k < 27; k++) if (hand >> k & 1) key(k, 0);
}
static void shot(const char *dir, const char *n) { char p[300]; FILE *f; int i; bc_draw(&b, &cv, ms); snprintf(p, sizeof p, "%s/%s.ppm", dir, n); f = fopen(p, "wb"); fprintf(f, "P6 240 240 255\n"); for (i = 0; i < 240*240; i++) { uint32_t c = GPIX_RGB(cv.px[i]); fputc(c >> 16, f); fputc(c >> 8 & 255, f); fputc(c & 255, f); } fclose(f); }
int main(int c, char **v)
{
    static const signed char MEL[] = {23,-1,21,19, 16,-1,19,-1, 21,-1,18,14, 18,-1,14,-1, 19,-1,21,23, 26,-1,23,-1, 19,-1,16,12, 16,-1,19,-1};
    char p[300]; int i;
    (void)c; fm1_official_plugins(); g_init(&cv, 240, 240); k_init(&app); bc_init(&b); bc_apply_sound(&b, &app); app.master = 80; k_audio_init(&au, 44100); k_audio_sync(&au, &app); b.battery = 4;
    if (!strcmp(v[2], "levels")) {
        for (i = 0; i < BC_SOUNDS; i++) { bc_button(&b, BC_BTN_PLAY, ms); b.sound = i; b.sound_dirty = 1; run(300); peak = 0; sum2 = 0; ns = 0; run(13700); printf("%d %-14s peak %.3f rms %.1f dB", i, bc_sound_name(i), peak, 10*log10(sum2/ns)); bc_button(&b, BC_BTN_PLAY, ms); run(1500);
            mode(BC_SONG, 0); while (b.song) bc_turn(&b, BC_K1, -1, ms); peak = 0; sum2 = 0; ns = 0; bc_button(&b, BC_BTN_PLAY, ms); run(20000); printf("  | song peak %.3f rms %.1f dB", peak, 10*log10(sum2/ns)); bc_button(&b, BC_BTN_PLAY, ms);
            mode(BC_PRACTICE, 0); b.follow = 1; run(1500); peak = 0; bc_button(&b, BC_BTN_PLAY, ms); run(3000); printf("  | click peak %.3f\n", peak); bc_button(&b, BC_BTN_PLAY, ms); mode(BC_LISTEN, 0); run(1500); }
        return 0;
    }
    if (!strcmp(v[2], "mix")) {          /* how loud each part is next to the others, on a small speaker */
        #define DB (10*log10(hp2/ns + 1e-12))
        #define ZERO (hp2 = 0, ns = 0, peak = 0)
        for (i = 0; i < BC_SOUNDS; i++) {
            double me, chords, tune, back, click, mine; int q, k; b.sound = i; b.bpm = 90;
            mode(BC_FREE, 0); b.hits = 2; solo = 1; run(1500); ZERO; for (q = 0; q < 32; q++) { k = MEL[q]; if (k < 0) k = 16; if (!bc_playable(&b, k)) k = 14; key(k, 1); run(300); key(k, 0); run(33); } me = DB;
            solo = 6; bc_button(&b, BC_BTN_PLAY, ms); run(300); ZERO; run(10700); chords = DB; bc_button(&b, BC_BTN_PLAY, ms); run(1500);
            mode(BC_SONG, 0); while (b.song) bc_turn(&b, BC_K1, -1, ms); solo = 2; bc_button(&b, BC_BTN_PLAY, ms); ZERO; run(18000); tune = DB; bc_button(&b, BC_BTN_PLAY, ms); run(1500); while (b.song) bc_turn(&b, BC_K1, -1, ms);
            solo = 4; bc_button(&b, BC_BTN_PLAY, ms); ZERO; run(18000); back = DB; bc_button(&b, BC_BTN_PLAY, ms); run(1500);
            mode(BC_PRACTICE, 0); b.follow = 1; b.style = BC_BLOCK; b.hits = 2; solo = 8; bc_button(&b, BC_BTN_PLAY, ms); ZERO; run(5000); click = peak; bc_button(&b, BC_BTN_PLAY, ms); solo = 1; run(1500); ZERO; key(7, 1); key(11, 1); key(14, 1); run(600); mine = peak; key(7, 0); key(11, 0); key(14, 0);
            printf("%-14s free: mine %.1f chords %.1f (%+.1f) | song: tune %.1f chords %.1f (%+.1f) | click peak %.2f, my chord %.2f\n", bc_sound_name(i), me, chords, me - chords, tune, back, tune - back, click, mine);
        }
        return 0;
    }
    if (!strcmp(v[2], "songs")) {
        snprintf(p, sizeof p, "%s/songs.raw", v[1]); fa = fopen(p, "wb"); b.sound = v[3] ? atoi(v[3]) : 0; b.sound_dirty = 1; mode(BC_SONG, 0); bc_button(&b, BC_BTN_PLAY, ms);
        for (i = 0; i < 6; i++) { int at = frame; float top = peak; peak = 0; while (b.song == i) run(50); printf("%s %d s, peak %.2f\n", bc_song_name(i), (frame - at) / 60, peak); if (top > peak) peak = top; } fclose(fa); printf("peak %.3f\n", peak); return 0;
    }
    if (!strcmp(v[2], "shots")) {
        bc_button(&b, BC_BTN_HOME, ms); bc_turn(&b, BC_SELECT, 1, ms); shot(v[1], "01_menu"); bc_button(&b, BC_BTN_HOME, ms);
        bc_turn(&b, BC_SELECT, 1, ms); shot(v[1], "02_follow_wait"); bc_button(&b, BC_BTN_PLAY, ms); run(1900); shot(v[1], "03_count"); follow(1700); shot(v[1], "04_good"); follow(3000); run(3500); shot(v[1], "05_miss"); run(6500); shot(v[1], "06_round"); bc_button(&b, BC_BTN_PLAY, ms);
        for (i = 0; i < 3; i++) bc_turn(&b, BC_K4, 1, ms); bc_turn(&b, BC_SELECT, -1, ms); shot(v[1], "07_rhythm");
        mode(BC_FREE, 0); bc_button(&b, BC_BTN_PLAY, ms); run(4500); key(16, 1); run(30); shot(v[1], "08_free"); key(16, 0); bc_button(&b, BC_BTN_EDIT, ms); run(3500); shot(v[1], "09_seven"); bc_button(&b, BC_BTN_PLAY, ms);
        mode(BC_SONG, 0); shot(v[1], "10_song"); bc_button(&b, BC_BTN_PLAY, ms); run(9000); shot(v[1], "11_song_run"); for (i = 0; i < 4; i++) bc_turn(&b, BC_K1, 1, ms); run(2650); shot(v[1], "12_minuet"); return 0;
    }
    snprintf(p, sizeof p, "%s/v.raw", v[1]); fv = fopen(p, "wb"); snprintf(p, sizeof p, "%s/a.raw", v[1]); fa = fopen(p, "wb");
    b.bpm = 96; run(600); for (i = 0; i < 6; i++) { bc_turn(&b, BC_K1, 1, ms); run(180); } bc_button(&b, BC_BTN_PLAY, ms); run(10000); bc_button(&b, BC_BTN_PLAY, ms); run(400);   /* a new progression: F G Em Am */
    mode(BC_PRACTICE, 500); bc_turn(&b, BC_SELECT, 1, ms); run(600); bc_button(&b, BC_BTN_PLAY, ms); follow(13000); bc_button(&b, BC_BTN_PLAY, ms); run(500);     /* with the metronome */
    mode(BC_FREE, 500); while (b.prog != 1) bc_turn(&b, BC_K1, -1, ms); bc_turn(&b, BC_K4, 1, ms); run(600); bc_button(&b, BC_BTN_PLAY, ms);                       /* free play over C G Am F */
    for (i = 0; i < 64; i++) { const int k = MEL[i % 32]; int q; if (k >= 0) { for (q = 0; q < 27; q++) if (hand >> q & 1) key(q, 0); if (bc_playable(&b, k)) key(k, 1); } run(i % 8 == 7 ? 313 : 312); }
    for (i = 0; i < 27; i++) if (hand >> i & 1) key(i, 0);
    bc_button(&b, BC_BTN_PLAY, ms); run(500); mode(BC_SONG, 600);
    for (i = 0; i < 4; i++) { bc_button(&b, BC_BTN_PLAY, ms); run(i == 2 ? 13000 : 10000); bc_button(&b, BC_BTN_PLAY, ms); run(500); if (i < 3) bc_turn(&b, BC_K1, 1, ms); run(400); }   /* four pieces, their openings */
    printf("peak %.3f, %d s\n", peak, frame/60); fclose(fv); fclose(fa); return 0;
}
