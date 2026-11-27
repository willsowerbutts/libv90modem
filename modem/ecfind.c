/* Where has our echo gone? See ecfind.h. */
#include <string.h>
#include "ecfind.h"
#ifdef P34D_TRACE
#include <stdio.h>
#endif

typedef char ecf_hist_fits[ECF_HIST >= ECF_LAGS + 2 * ECF_BLK && ECF_YHIST >= ECF_SPAN + 2 * ECF_BLK && ECF_SPAN % ECF_BLK == 0 ? 1 : -1];

/* halved: eight products then fit an int32 */
#define HALF_MAX 16383
static int16_t half(int32_t v)
{
    v >>= 1;
    return (int16_t)(v > HALF_MAX ? HALF_MAX : v < -HALF_MAX ? -HALF_MAX : v);
}

void ecfind_start(ecfind_t *f)
{
    memset(f->c, 0, sizeof f->c);
    f->n = 0; f->ee = 0; f->on = 1;
    /* the first whole block that begins after now */
    f->upto = (f->pos / ECF_BLK + 1) * ECF_BLK + ECF_BLK;
    f->lag = ECF_LAGS;
}

/* the blocks ending at last_y (always a whole block of the ring) and last_e */
static int64_t dot(const ecfind_t *f, uint32_t last_y, uint32_t last_e)
{
    const int16_t *y = &f->y[(last_y - (ECF_BLK - 1)) & (ECF_YHIST - 1)];
    const int16_t *e = &f->e[(last_e - (ECF_BLK - 1)) & (ECF_HIST - 1)];
    int64_t s = 0;
    int j;
    /* on ARMv5 two loads and a multiply-accumulate each */
    for (j = 0; j < ECF_BLK; j += 8) {
        int32_t a = (int32_t)y[j] * e[j];
        a += (int32_t)y[j + 1] * e[j + 1]; a += (int32_t)y[j + 2] * e[j + 2]; a += (int32_t)y[j + 3] * e[j + 3];
        a += (int32_t)y[j + 4] * e[j + 4]; a += (int32_t)y[j + 5] * e[j + 5]; a += (int32_t)y[j + 6] * e[j + 6];
        s += a + (int32_t)y[j + 7] * e[j + 7];
    }
    return s;
}

void ecfind_put(ecfind_t *f, int32_t e, int32_t y)
{
    uint32_t i, j;
    int to;
    f->e[f->pos & (ECF_HIST - 1)] = half(e);
    if ((f->pos & (ECF_HIST - 1)) < ECF_BLK) f->e[ECF_HIST + (f->pos & (ECF_HIST - 1))] = half(e);
    f->y[f->pos & (ECF_YHIST - 1)] = half(y);
    f->pos++;
    if (!f->on || (int32_t)(f->pos - f->upto) < 0) return;
    i = f->pos - f->upto;
    if (i == 0) f->lag = 0;
    to = (int)((i + 1) * ECF_LAGS / ECF_BLK);
    /* y ECF_SPAN late, so that the estimate's future is there for an echo come earlier */
    for (; f->lag < to; f->lag++)
        f->c[f->lag] += dot(f, f->upto - 1 - ECF_SPAN, f->upto - 1 - (uint32_t)f->lag);
    if (i == ECF_BLK - 1) {
        for (j = 0; j < ECF_BLK; j++) {
            int32_t v = f->e[(f->upto - 1 - ECF_SPAN - j) & (ECF_HIST - 1)];
            f->ee += (int64_t)v * v;
        }
        f->n += ECF_BLK;
        f->upto += ECF_BLK;
    }
}

void ecfind_peak(const ecfind_t *f, int lo, int hi, ecfind_peak_t *p)
{
    int64_t max = 0, best = INT64_MIN, sum = 0, b;
    int k, sh = 0, n = 0;
    p->at = 0; p->z10 = 0; p->gain16 = 0;
    for (k = 0; k < ECF_LAGS; k++) {
        int64_t v = f->c[k] < 0 ? -f->c[k] : f->c[k];
        if (v > max) max = v;
    }
    while (max >> sh >= (1 << 20)) sh++;
    for (k = lo + ECF_SPAN < 0 ? 0 : lo + ECF_SPAN; k <= hi + ECF_SPAN && k < ECF_LAGS; k++)
        if (f->c[k] > best) { best = f->c[k]; p->at = k - ECF_SPAN; }
    for (k = 0; k < ECF_LAGS; k++) {
        int64_t v = f->c[k] >> sh;
        int d = k - ECF_SPAN - p->at;
        if (d >= -ECF_NEAR && d <= ECF_NEAR) continue;
        sum += v * v; n++;
    }
    if (best == INT64_MIN) return;
    b = best >> sh;
    if (b <= 0 || sum <= 0 || n == 0 || f->ee <= 0) return;
    while (p->z10 < 999 && (int64_t)(p->z10 + 1) * (p->z10 + 1) * sum <= 100 * b * b * n) p->z10++;
    p->gain16 = (int)(best > f->ee * 256 ? 4096 : best * 16 / f->ee);
}

#define MIN_N     1024          /* samples before moved, before stayed */
/* moved: stands out this far (farther, sooner), and from where it was, or any
 * other, by OVER_Z10; two that are alike both grow, so by a quarter too */
#define MOVED_Z10(n) ((n) < 2048 ? 70 : (n) < 4096 ? 60 : 50)
#define OVER_Z10(n)  ((n) < 2048 ? 30 : 15)
/* stayed: the same, 1 s at the most */
#define MIN_STAY  2048
#define STAY_Z10(n) ((n) < 4096 ? 90 : (n) < 8192 ? 60 : 25)

#define HINT_Z10  30
#define HINT_OVER 20            /* over where it was */
int ecfind_verdict(const ecfind_t *f, int hint, int *d)
{
    ecfind_peak_t m, l, s, r, h;
    ecfind_peak(f, -ECF_SPAN, -ECF_MOVE - 1, &m);
    ecfind_peak(f, ECF_MOVE + 1, ECF_SPAN, &l);
    ecfind_peak(f, -ECF_MOVE, ECF_MOVE, &s);
    if (l.z10 > m.z10) m = l;
    *d = m.at;
    /* the next best, anywhere: tones have many */
    ecfind_peak(f, -ECF_SPAN, m.at - ECF_NEAR - 1, &r);
    ecfind_peak(f, m.at + ECF_NEAR + 1, ECF_SPAN, &l);
    if (l.z10 > r.z10) r = l;
#ifdef P34D_TRACE
    printf("          V.34 echo search, %d samples: %+d (z %.1f, gain %.2f), where it was: z %.1f, gain %.2f\n",
           (int)f->n, m.at, m.z10 / 10.0, m.gain16 / 16.0, s.z10 / 10.0, s.gain16 / 16.0);
#endif
    if (hint > ECF_MOVE && hint <= ECF_SPAN - ECF_MOVE && f->n >= MIN_N) {
        ecfind_peak(f, hint - ECF_MOVE, hint + ECF_MOVE, &h);
#ifdef P34D_TRACE
        printf("          V.34 echo search: %+d, as the gap in what we received says, z %.1f, gain %.2f\n", h.at, h.z10 / 10.0, h.gain16 / 16.0);
#endif
        if (h.z10 >= HINT_Z10 && h.z10 >= s.z10 + HINT_OVER && h.gain16 >= 8 && h.gain16 <= 26) { *d = h.at; return ECF_MOVED; }
    }
    if (r.z10 < s.z10) r.z10 = s.z10;
    if (f->n >= MIN_N && m.z10 >= MOVED_Z10(f->n) && m.z10 >= r.z10 + OVER_Z10(f->n) && m.z10 * 3 >= r.z10 * 4
        && m.gain16 >= 8 && m.gain16 <= 26) return ECF_MOVED;
    if (f->n >= MIN_STAY && s.z10 >= STAY_Z10(f->n) && s.gain16 >= 8 && s.z10 + 5 >= m.z10) return ECF_STAYED;
    return ECF_OPEN;
}

int64_t ecfind_power(const ecfind_t *f) { return f->n > 0 ? f->ee * 4 / f->n : 0; }
