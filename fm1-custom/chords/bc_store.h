/* SPDX-License-Identifier: MPL-2.0 */
/* The settings in one flash sector, as a log: a record of 32 bytes appended at each save, the sector erased only when it is full.
 * A sector that holds anything else is never written. */
#ifndef BC_STORE_H
#define BC_STORE_H
#include <stdint.h>
#include <string.h>
#define BC_CFG 16
#define BCS_N 120                    /* the records end at 0xF00 (the update loader looks at the bytes there) */
#define BCS_MAGIC 0x31434342u        /* "BCC1" */
typedef struct { int (*read)(uint32_t off, void *p, uint32_t n); int (*erase)(void); int (*prog)(uint32_t off, const void *p, uint32_t n); } BcStoreOps;
typedef struct { uint32_t magic, seq; uint8_t cfg[BC_CFG]; uint32_t rsv, sum; } BcRec;
static uint32_t bcs_sum(const BcRec *r) { const uint8_t *p = (const uint8_t *)r; uint32_t h = 2166136261u, i; for (i = 0; i < 28u; i++) h = (h ^ p[i]) * 16777619u; return h; }
static int bcs_blank(const BcRec *r) { const uint8_t *p = (const uint8_t *)r; uint32_t i; for (i = 0; i < 32u; i++) if (p[i] != 0xFF) return 0; return 1; }
/* the place of the next record (BCS_N: full), the last good one in *last; -1 unreadable, -2 not ours */
static int bcs_scan(const BcStoreOps *o, BcRec *last, int *have)
{
    BcRec r; int i;
    *have = 0;
    for (i = 0; i < BCS_N; i++) {
        if (o->read((uint32_t)i * 32u, &r, sizeof r)) return -1;
        if (bcs_blank(&r)) break;
        if (r.magic != BCS_MAGIC) { if (!*have) return -2; continue; }   /* (after ours: a torn write, stepped over) */
        if (r.sum == bcs_sum(&r)) { *last = r; *have = 1; }
    }
    if (i == 0) {                                /* the first is blank: so must the sector be */
        int j; for (j = 1; j < 128; j++) { if (o->read((uint32_t)j * 32u, &r, sizeof r)) return -1; if (!bcs_blank(&r)) return -2; }
    }
    return i;
}
static int bcs_load(const BcStoreOps *o, uint8_t *cfg) { BcRec r; int have, n = bcs_scan(o, &r, &have); if (n < 0) return n; if (!have) return 1; memcpy(cfg, r.cfg, BC_CFG); return 0; }
static int bcs_save(const BcStoreOps *o, const uint8_t *cfg)
{
    BcRec r, w; int have, n = bcs_scan(o, &r, &have);
    if (n < 0) return n;
    if (have && !memcmp(r.cfg, cfg, BC_CFG)) return 0;
    memset(&w, 0, sizeof w); w.magic = BCS_MAGIC; w.seq = have ? r.seq + 1u : 1u; memcpy(w.cfg, cfg, BC_CFG); w.sum = bcs_sum(&w);
    if (n >= BCS_N) { if (o->erase()) return -3; n = 0; }
    if (o->prog((uint32_t)n * 32u, &w, sizeof w)) return -4;
    if (o->read((uint32_t)n * 32u, &r, sizeof r) || memcmp(&r, &w, sizeof w)) return -5;
    return 0;
}
#endif
