/* SPDX-License-Identifier: MPL-2.0 */
/* Basic chord practice for the FM-1: portable, no hardware here. The platform hands in keys, buttons, knobs and the time,
 * and takes notes, LED levels and the picture. Keys: 0 = F3 (MIDI 53) .. 26 = G5. */
#ifndef BC_CHORDS_H
#define BC_CHORDS_H
#include "kreisel.h"
#include "gfx.h"
enum { BC_LISTEN, BC_PRACTICE, BC_FREE, BC_SONG, BC_MODES };
enum { BC_ROLL, BC_BLOCK };
enum { BC_BTN_PLAY, BC_BTN_HOME, BC_BTN_EDIT, BC_BTN_OTHER };
enum { BC_F_NONE, BC_F_GOOD, BC_F_EARLY, BC_F_LATE, BC_F_MISS };      /* what the beat said of the last step */
enum { BC_K1, BC_K2, BC_K3, BC_K4, BC_SOUND, BC_VOLUME, BC_SELECT, BC_ENC_OTHER };
#define BC_FULL 64
#define BC_DIM 14
#define BC_KEYS 27
#define BC_LOW 53
#define BC_SOUNDS 8
#define BC_SONGS 6
#define BC_CFG_BYTES 16
#define BC_PROGS 10
#define BC_TRK_PLAYER 0      /* the player's own notes: MIDI channel 1 */
#define BC_TRK_DEMO 1        /* the machine's chords, a piece's tune: MIDI channel 2 */
#define BC_TRK_BACK 2        /* its bass, a piece's chords and left hand: MIDI channel 3 */
#define BC_TRK_CLICK 3       /* the metronome: not sent */
typedef struct { uint8_t track, note, vel; } BcNote;   /* vel 0: off */
typedef struct {
    uint8_t mode, style, prog, beats, hits, sound, volume;   /* hits: 0 once a bar, 1 twice, 2 every beat, 3 a rhythm */
    uint8_t follow, seven, song, once;    /* practice with the beat; free play on seven notes; the piece, that one over and over */
    uint16_t bpm;
    uint8_t playing, bar, step;           /* bar 0..3; step within the bar */
    uint8_t done;                         /* practice, block: the chord is right and still held */
    uint32_t held, fresh, sounding;       /* keys down; pressed since this step began; the player's keys that sound */
    uint32_t demo;                        /* the machine's keys sounding */
    int8_t wrong; uint32_t wrong_ms;      /* the last wrong key, -1 none */
    uint16_t rounds, misses, last_misses;
    uint32_t acc, half, last_ms, audition_off;
    uint8_t menu, menu_at, count;         /* the mode list up; the count-in bar runs */
    uint32_t fhit, nhit; uint8_t fstate, nstate, bar_bad, bar_run, bars_good, last_good, feedback; uint32_t fb_ms;
    uint16_t song_bpm, pos, ev;           /* a piece: its tempo, the place in 1/12 beats, the next event */
    struct { uint8_t note, track, light; uint16_t off, dark; } on[16];
    uint8_t click, harm, vol_show; uint32_t click_ms, vol_ms;    /* the click sounding; the piece's chord in hand; the level just turned */
    uint32_t lit_was;
    uint32_t good_ms;
    int battery, charging;
    uint8_t dirty, sound_dirty;
    BcNote q[64]; uint8_t qr, qw;
} BcApp;
void bc_init(BcApp *b);
void bc_apply_sound(BcApp *b, KApp *app);      /* the sound and level onto the two tracks, if changed */
void bc_key(BcApp *b, int key, int down, uint32_t ms);
void bc_button(BcApp *b, int button, uint32_t ms);
void bc_turn(BcApp *b, int enc, int d, uint32_t ms);
void bc_tick(BcApp *b, uint32_t ms);
int bc_take_note(BcApp *b, BcNote *n);
void bc_config_get(const BcApp *b, uint8_t *cfg);      /* what is remembered: BC_CFG_BYTES */
void bc_config_set(BcApp *b, const uint8_t *cfg);      /* (each value checked; anything odd keeps its default) */
uint32_t bc_due(const BcApp *b);               /* ms to the machine's next note; large when none */
int bc_led_key(const BcApp *b, int key);       /* 0, BC_DIM or BC_FULL */
int bc_led_button(const BcApp *b, int button);
void bc_draw(const BcApp *b, GCanvas *c, uint32_t ms);
/* for the tests */
uint32_t bc_chord_mask(int prog, int bar);
uint32_t bc_step_mask(const BcApp *b);
int bc_steps(const BcApp *b);
const char *bc_chord_name(int prog, int bar);
const char *bc_sound_name(int i);
const char *bc_song_name(int i);
int bc_song_ticks(int i);
const char *bc_song_chord(const BcApp *b);    /* the piece's chord in hand */
int bc_playable(const BcApp *b, int key);     /* free play: 2 a chord note, 1 the scale's, 0 silent */
#endif
