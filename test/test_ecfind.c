/* modem/ecfind: the correlation against the sum written out, and the verdict
 * on an echo that moved, stayed, or is not there, under a far end's signal
 * 25 dB louder. */
#include "test.h"
#include "../sim/noise.h"
#include "../modem/ecfind.h"

#define N 20000
static ecfind_t f;
static int32_t E[N], Y[N];

static int half(int32_t v) { v >>= 1; return v > 16383 ? 16383 : v < -16383 ? -16383 : v; }

/* the echo at samples later (gain g), a search from sample 2000 on; judged
 * every 1024 samples, as v34dx does */
static int search(rng_t *r, int at, double g, int *d, int *n)
{
    int k, v = ECF_OPEN;
    memset(&f, 0, sizeof f);
    for (k = 0; k < N; k++) E[k] = (int32_t)floor(240 * rng_gauss(r) + 0.5);
    for (k = 0; k < N && v == ECF_OPEN; k++) {
        double y = 4300 * rng_gauss(r);
        if (k >= at && k - at < N) y += g * E[k - at];
        if (k == 2000) ecfind_start(&f);
        ecfind_put(&f, E[k], (int32_t)floor(y + 0.5));
        if (f.on && f.n > 0 && f.n % 1024 == 0 && f.pos + 1 == f.upto) v = ecfind_verdict(&f, 0, d);
    }
    *n = f.n;
    return v;
}

int main(void)
{
    static const int at[] = { 160, -160, 80, 75, -89, 3, -3, ECF_SPAN, -ECF_SPAN };
    rng_t r;
    unsigned k, j;
    int lag, d, n, v, moved = 0, wrong = 0, stayed = 0, worst = 0;

    /* every lag, full scale and past it */
    rng_seed(&r, 1);
    memset(&f, 0, sizeof f);
    for (k = 0; k < N; k++) {
        E[k] = (int32_t)(20000 * rng_gauss(&r)); Y[k] = (int32_t)(20000 * rng_gauss(&r));
        if (k == 2345) ecfind_start(&f);
        ecfind_put(&f, E[k], Y[k]);
    }
    CHECK(f.n > 16000 && f.n % ECF_BLK == 0);
    for (lag = 0; lag < ECF_LAGS; lag++) {
        /* the block under way is in the lags done so far */
        unsigned end = f.upto - ECF_BLK + (lag < f.lag && f.lag < ECF_LAGS ? ECF_BLK : 0), from = f.upto - ECF_BLK - (unsigned)f.n;
        int64_t s = 0;
        for (j = from; j < end; j++) s += (int64_t)half(Y[j - ECF_SPAN]) * half(E[j - (unsigned)lag]);
        if (s != f.c[lag]) wrong++;
    }
    CHECK_EQ_I(wrong, 0);

    /* moved: found, to the sample */
    rng_seed(&r, 2);
    for (k = 0; k < sizeof at / sizeof at[0]; k++) {
        v = search(&r, at[k], 1.0, &d, &n);
        if (v == ECF_MOVED && d == at[k]) moved++;
        if (n > worst) worst = n;
        printf("  echo %+d samples: %s %+d after %d samples\n", at[k], v == ECF_MOVED ? "moved" : v == ECF_STAYED ? "stayed" : "open", d, n);
    }
    CHECK_EQ_I(moved, (int)(sizeof at / sizeof at[0])); CHECK(worst <= 16384);
    /* stayed */
    for (k = 0; k < 10; k++) if (search(&r, 0, 1.0, &d, &n) == ECF_STAYED) stayed++;
    CHECK_EQ_I(stayed, 10);
    /* none there, or one three times as loud as the canceller's: neither */
    CHECK_EQ_I(search(&r, 0, 0, &d, &n), ECF_OPEN);
    CHECK_EQ_I(search(&r, 100, 3.0, &d, &n), ECF_OPEN);
    /* two echoes alike: which of them is not for it to say */
    memset(&f, 0, sizeof f);
    for (k = 0, v = ECF_OPEN; k < N && v == ECF_OPEN; k++) {
        double y = 1000 * rng_gauss(&r) + (k >= 200 ? E[k - 200] + E[k - 60] : 0);
        if (k == 2000) ecfind_start(&f);
        ecfind_put(&f, E[k], (int32_t)floor(y + 0.5));
        if (f.on && f.n > 0 && f.n % 1024 == 0 && f.pos + 1 == f.upto) v = ecfind_verdict(&f, 0, &d);
    }
    CHECK_EQ_I(v, ECF_OPEN);
    T_REPORT("ecfind");
}
