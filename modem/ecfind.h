/* Where has our echo gone? In data mode the echo cancellers do not adapt; an
 * echo that moves (a packet network's jitter buffer) is no longer cancelled,
 * though its shape is as it was. The canceller's estimate of it, correlated
 * with what is received, has a peak where the echo is now: the far end's
 * signal, some 25 dB louder than a typical echo, is the noise, and takes a
 * second or so to average out. Fixed-point, no allocation. */
#ifndef V90D_MODEM_ECFIND_H
#define V90D_MODEM_ECFIND_H
#include <stdint.h>

#define ECF_SPAN 320            /* searches this many samples (40 ms) earlier and later; a multiple of ECF_BLK */
#define ECF_LAGS (2 * ECF_SPAN + 1)
#define ECF_BLK  64             /* samples correlated at a time, a 64th of the lags each tick */
#define ECF_HIST 1024           /* >= ECF_LAGS + 2 ECF_BLK; a power of two, as ECF_YHIST */
#define ECF_YHIST 512           /* >= ECF_SPAN + 2 ECF_BLK */

typedef struct {
    int16_t  e[ECF_HIST + ECF_BLK];     /* estimate, halved; its first block again at the end */
    int16_t  y[ECF_YHIST];      /* received, all but this echo cancelled, halved */
    uint32_t pos;               /* samples put */
    uint32_t upto;              /* the block being correlated ends before this one */
    int      on, lag;           /* running; lags of the block done so far */
    int32_t  n;                 /* samples correlated over every lag */
    int64_t  ee;                /* the estimate's energy over them */
    int64_t  c[ECF_LAGS];       /* echo ECF_SPAN samples earlier .. later */
} ecfind_t;


void ecfind_start(ecfind_t *f);
/* Each sample: what the canceller took out, and that plus what was left. */
void ecfind_put(ecfind_t *f, int32_t e, int32_t y);

/* The peak, among lags lo .. hi samples later than the estimate (negative:
 * earlier): where, how far it stands out (0.1 of the RMS of the lags not
 * within ECF_NEAR of it), and its height, in 1/16 of the estimate's own. */
#define ECF_NEAR 6
typedef struct { int at; int z10; int gain16; } ecfind_peak_t;
void ecfind_peak(const ecfind_t *f, int lo, int hi, ecfind_peak_t *p);

/* The estimate's power over the samples correlated. */
int64_t ecfind_power(const ecfind_t *f);

/* What the search says so far. Moved: *d samples later. hint, when not 0:
 * where it is likely to be if it moved (a slot of that length filled in what
 * we received: a jitter buffer that grew by it, or a packet lost); weighed
 * against where it was alone, it needs to stand out less than anywhere. */
enum { ECF_OPEN, ECF_MOVED, ECF_STAYED };
#define ECF_MOVE 2              /* an echo that moved no more than this has not moved */
int  ecfind_verdict(const ecfind_t *f, int hint, int *d);

#endif
