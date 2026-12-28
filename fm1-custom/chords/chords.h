/* SPDX-License-Identifier: MPL-2.0 */
/* Basic chord practice for the FM-1: portable, no hardware here. The platform hands in keys, buttons, knobs and the time,
 * and takes notes, LED levels and the picture. Keys: 0 = F3 (MIDI 53) .. 26 = G5. */
#ifndef BC_CHORDS_H
#define BC_CHORDS_H
#include "kreisel.h"
#include "gfx.h"
enum { BC_LISTEN, BC_PRACTICE };
enum { BC_ROLL, BC_BLOCK };
enum { BC_BTN_PLAY, BC_BTN_HOME, BC_BTN_EDIT, BC_BTN_OTHER };
enum { BC_K1, BC_K2, BC_K3, BC_K4, BC_SOUND, BC_VOLUME, BC_ENC_OTHER };
#define BC_FULL 64
#define BC_DIM 14
#define BC_KEYS 27
#define BC_LOW 53
#define BC_SOUNDS 8
#define BC_TRK_PLAYER 0      /* the player's own notes: MIDI channel 1 */
#define BC_TRK_DEMO 1        /* the machine's: MIDI channel 2 */
typedef struct { uint8_t track, note, vel; } BcNote;   /* vel 0: off */
typedef struct {
    uint8_t mode, style, prog, beats, hits, sound, volume;   /* hits: 0 once a bar, 1 twice, 2 every beat */
    uint16_t bpm;
    uint8_t playing, bar, step;           /* bar 0..3; step within the bar */
    uint8_t done;                         /* practice, block: the chord is right and still held */
    uint32_t held, fresh, sounding;       /* keys down; pressed since this step began; the player's keys that sound */
    uint32_t demo;                        /* the machine's keys sounding */
    int8_t wrong; uint32_t wrong_ms;      /* the last wrong key, -1 none */
    uint16_t rounds, misses, last_misses;
    uint32_t acc, half, last_ms, audition_off;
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
#endif
