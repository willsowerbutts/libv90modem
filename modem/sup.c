/* The link supervisor's measurements. See sup.h. */
#include <string.h>
#include "sup.h"
#include "probe.h"

static int16_t db16(int v) { return (int16_t)(v < -32767 ? -32767 : v > 32767 ? 32767 : v); }
/* probe_log2q8_32 of a positive power, halved to fit 32 bits (shift: how
 * often, so that its ratios to others keep their dB); 0 or below: as 1 */
static int32_t lg32(int64_t v, int *shift)
{
    int k = 0;
    if (v < 1) v = 1;
    while (v > 0x7FFFFFFF) { v >>= 1; k++; }
    if (shift) *shift = k;
    return probe_log2q8_32((uint32_t)v);
}
/* v34up_rate_n's rule in 32 bits: the same result (floor((x / 10) / 2400)
 * is x / 24000, C's truncation included) */
static int rate_n32(int snr_db10, int sym_rate)
{
    return sym_rate * ((snr_db10 - V34UP_SNR0_DB10) * 10 / 30) / 24000;
}
static uint16_t ms16(int64_t ms) { return (uint16_t)(ms < 0 ? 0 : ms >= SUP_NONE_MS ? SUP_NONE_MS - 1 : ms); }

void sup_raw_clear(sup_meas_t *m)
{
    m->ms = 0; m->phase = m->rungs = 0; m->evid = 0;
    m->snr_db10 = m->avg_db10 = m->margin_db10 = m->fit_bps100 = SUP_NA;
    m->step_db10 = m->best_db10 = m->level_db10 = SUP_NA;
    m->below_best_s = m->run = 0;
    m->since_hole_ms = m->hole_ms = SUP_NONE_MS;
    m->echo_move = 0; m->tx_bps = m->rx_bps = 0;
}

void sup_init(sup_t *s)
{
    memset(s, 0, sizeof *s);
    sup_raw_clear(&s->m);
    s->gap_age = s->slip_age = SUP_AGE_NONE;
}

#define LG_65536 (16 << 8)                      /* probe_log2q8_32(65536) */
#define LG_REF2  (25 << 8)                      /* ... of 2 QRX_REF^2 */
typedef char sup_check_ref[2 * QRX_REF * QRX_REF == 1 << 25 ? 1 : -1];

void sup_from_v34up(sup_meas_t *m, const v34up_t *u, int sym_rate)
{
    int32_t lmean = lg32(v34up_mse_mean(u), NULL), lz;
    int avg = probe_db10_q8(LG_65536 - lmean), n, k;
    m->snr_db10 = db16(probe_db10_q8(LG_65536 - lg32(u->rx.mse, NULL)));
    m->avg_db10 = db16(avg);
    if (u->mse_limit > 0) m->margin_db10 = db16(probe_db10_q8(lg32(u->mse_limit, NULL) - lmean));
    n = sym_rate > 0 ? rate_n32(avg - SUP_MARGIN_DB10, sym_rate) : 0;
    m->fit_bps100 = (int16_t)(n > 0 ? n * 24 : 0);
    lz = lg32(u->zpw, &k);
    m->level_db10 = db16(probe_db10_q8(lz + (k << 8) - LG_REF2));
    m->run = (uint16_t)(u->run > 0xFFFF ? 0xFFFF : u->run < 0 ? 0 : u->run);
    /* a hole now (sup_tick runs since_hole_ms on from it): the only
     * division by the symbol rate, once a hole */
    if (sym_rate > 0 && (int64_t)u->since_hole * 100 < sym_rate) {
        m->since_hole_ms = 0;
        m->hole_ms = ms16((int64_t)u->hole_len * 1000 / sym_rate);
    }
    if (u->mse_limit > 0 && (int64_t)u->rx.mse > 16 * (int64_t)u->mse_limit) m->evid |= SUP_EV_COLLAPSE;
    if (u->rx.mse > V34UP_DEAD_MSE) m->evid |= SUP_EV_DEAD;
    if (u->zpw < (int64_t)QRX_REF * QRX_REF / 8) m->evid |= SUP_EV_LOST;
    if (u->rx_ready && v34_rx_frames_suspect(&u->vrx)) m->evid |= SUP_EV_FRAMES;
}

void sup_from_v32(sup_meas_t *m, const v32_t *v)
{
    int32_t avg = v->mse_avg > 0 ? v->mse_avg : v->rx.mse;     /* (0: v32's average taken afresh) */
    if (v->rate < 0) return;
    m->snr_db10 = db16(v32_snr_db10(v, v->rx.mse));
    m->avg_db10 = db16(v32_snr_db10(v, avg));
    m->margin_db10 = db16(v32_margin_db10(v, avg));
    if (v32_margin_db10(v, v->rx.mse) <= -120) m->evid |= SUP_EV_COLLAPSE;
}

void sup_from_v90a(sup_meas_t *m, const v90a_t *a)
{
    uint64_t e = 0, d = 0, p = (uint64_t)a->rx.pq;
    int s, ke, kd;
    int32_t le, ld;
    m->snr_db10 = db16(v90a_snr_db10(a));
    for (s = 0; s < 6; s++) { e += v90arx_mse_slot(&a->rx, s); d += a->dsn[s]; }
    if (!d) return;
    /* (its watch: degraded at twice the noise CP was designed for, collapsed
     * at 16 times; halved first, to fit an int64) */
    le = lg32((int64_t)(e >> 1), &ke); ld = lg32((int64_t)(d >> 1), &kd);
    m->margin_db10 = db16(probe_db10_q8(ld + (kd << 8) + (1 << 8) - le - (ke << 8)));
    if (e > 16 * d) m->evid |= SUP_EV_COLLAPSE;
    if (a->mse_ref && (p > 2 * a->mse_ref || 2 * p < a->mse_ref)) m->evid |= SUP_EV_LEVEL;
}

static uint32_t age_on(uint32_t age, uint32_t n) { return age >= SUP_AGE_NONE - 1 - n ? SUP_AGE_NONE - 1 : age + n; }

void sup_tick(sup_t *s, const sup_meas_t *raw, uint32_t n, unsigned gaps, unsigned slips)
{
    sup_meas_t *m = &s->m;
    int16_t best = m->best_db10;
    uint16_t hole = m->since_hole_ms, hole_ms = m->hole_ms;
    if (raw->phase == SUP_PH_RETRAIN || raw->phase == SUP_PH_NONE) {
        /* a new start-up: its data mode measured afresh, the call's best kept */
        s->n = 0; s->pos = 0; s->mode_n = s->hist_due = s->below_n = 0; s->level_ref_set = 0;
    }
    s->gap_age = gaps != s->gaps ? 0 : s->gap_age == SUP_AGE_NONE ? SUP_AGE_NONE : age_on(s->gap_age, n);
    s->slip_age = slips != s->slips ? 0 : s->slip_age == SUP_AGE_NONE ? SUP_AGE_NONE : age_on(s->slip_age, n);
    s->gaps = gaps; s->slips = slips;
    if (raw->since_hole_ms != SUP_NONE_MS) { hole = raw->since_hole_ms; hole_ms = raw->hole_ms; }
    else if (hole != SUP_NONE_MS) hole = ms16((int64_t)hole + n / 8);
    *m = *raw;
    m->since_hole_ms = hole; m->hole_ms = hole_ms;
    if (hole < 1000) m->evid |= SUP_EV_HOLE;
    m->best_db10 = best;
    m->step_db10 = 0;
    if (raw->phase == SUP_PH_DATA) {
        s->data_n += n; s->mode_n += n;
        if (m->avg_db10 != SUP_NA) {
            /* (hist[pos]: the oldest kept, a second ago once it is full; a
             * block longer than SUP_HIST_SAMPLES gives as many entries) */
            if (s->n >= SUP_HIST) m->step_db10 = db16(s->hist[s->pos] - m->avg_db10);
            for (s->hist_due += n; s->hist_due >= SUP_HIST_SAMPLES; s->hist_due -= SUP_HIST_SAMPLES) {
                s->hist[s->pos] = m->avg_db10;
                s->pos = (uint8_t)((s->pos + 1) % SUP_HIST);
                if (s->n < SUP_HIST) s->n++;
            }
            if (s->mode_n >= SUP_BEST_MS * 8 && (best == SUP_NA || m->avg_db10 > best)) m->best_db10 = m->avg_db10;
        }
        if (m->level_db10 != SUP_NA) {
            if (!s->level_ref_set && s->mode_n >= SUP_LEVEL_MS * 8) { s->level_ref = m->level_db10; s->level_ref_set = 1; }
            if (s->level_ref_set && (m->level_db10 - s->level_ref >= SUP_LEVEL_DB10
                                     || s->level_ref - m->level_db10 >= SUP_LEVEL_DB10)) m->evid |= SUP_EV_LEVEL;
        }
        /* the long-run watch (Will Sowerbutts's b0118df): under the call's
         * best by SUP_BELOW_DB10, and failing the rate in force */
        if (m->best_db10 != SUP_NA && m->avg_db10 != SUP_NA && m->avg_db10 <= m->best_db10 - SUP_BELOW_DB10
            && m->margin_db10 != SUP_NA && m->margin_db10 < 0) s->below_n = age_on(s->below_n, n);
        else s->below_n = 0;
    }
    if (m->step_db10 >= SUP_STEP_DB10) m->evid |= SUP_EV_STEP;
    if (s->gap_age < 8000) m->evid |= SUP_EV_HOST_GAP;         /* (a second) */
    if (s->slip_age < 8000) m->evid |= SUP_EV_HOST_SLIP;
    m->below_best_s = (uint16_t)(s->below_n / 8000 > 0xFFFF ? 0xFFFF : s->below_n / 8000);
    m->ms = s->data_n / 8;
}
