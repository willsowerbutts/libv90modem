/* The link supervisor's measurements (0.9.0, #23 stage 1; modem/sup.h),
 * through calls between two of ours (test/callpair.h):
 *   - none before the call connects (phase 0, ms 0, every figure SUP_NA);
 *   - V.34 (either end), V.90's answerer (its V.34 upstream), V.90's caller
 *     (its PCM downstream: margin and SNR), V.32bis (either end): in data
 *     mode the figures its receiver has, the rungs its engine has;
 *   - the call's best from 20 s into data mode, none before;
 *   - a step: the noise the answerer hears raised 20 dB, the step seen
 *     within a second (SUP_EV_STEP, step_db10 >= 6 dB) and gone a second
 *     after the average settles;
 *   - the host's reports: a gap (v90m_line_gap) and a hint (v90m_line_hint)
 *     as SUP_EV_HOST_GAP / _HOST_SLIP for a second, then not;
 *   - a hole: the answerer hears 40 ms of silence; SUP_EV_HOLE from within it
 *     until a second after its end, hole_ms about 40, since_hole_ms running on.
 * And probe_db10_32, the figures' 32-bit dB, against probe_db10: the same
 * result for every pair tried across the 32-bit range.
 * Linked with the development archive (api/v90modem_priv.h). */
#include <stdio.h>
#include <string.h>
#include "v90modem.h"
#include "test.h"
#include "../../api/v90modem_priv.h"
#include "callpair.h"
#include "../../modem/probe.h"

static void db32(void)
{
    uint32_t x = 12345u, a, b;
    long i, same = 0, n = 0;
    for (i = 0; i < 200000; i++) {
        x = x * 1103515245u + 12345u; a = (x >> 1) >> (x & 31);
        x = x * 1103515245u + 12345u; b = (x >> 1) >> (x & 31);
        if (!a) a = 1;
        if (!b) b = 1;
        n++; same += probe_db10_32(a, b) == probe_db10((int64_t)a, (int64_t)b);
    }
    printf("probe_db10_32 against probe_db10: %ld of %ld pairs the same\n", same, n);
    CHECK_EQ_I((int)same, (int)n);
}

#define RUNGS_V34 (SUP_RUNG_RENEG_SAME | SUP_RUNG_RATE_DOWN | SUP_RUNG_RETRAIN | SUP_RUNG_RATE_UP | SUP_RUNG_GIVE_UP)

static void show(const char *who, const sup_meas_t *m)
{
    printf("  %s: phase %d rungs %02x evid %03x ms %lu snr %d avg %d margin %d fit %d step %d best %d level %d"
           " below %u run %u hole %u/%u rates %ld/%ld\n", who, m->phase, m->rungs, m->evid, (unsigned long)m->ms,
           m->snr_db10, m->avg_db10, m->margin_db10, m->fit_bps100, m->step_db10, m->best_db10, m->level_db10,
           m->below_best_s, m->run, m->since_hole_ms, m->hole_ms, (long)m->tx_bps, (long)m->rx_bps);
}

static int run_to(cpair_t *p, long k_end)
{
    while (p->k < k_end) if (!cp_step(p)) return 0;
    return 1;
}

static void none_yet(const v90m_t *m)
{
    const sup_meas_t *s = &v90m__sup(m)->m;
    CHECK_EQ_I(s->phase, SUP_PH_NONE); CHECK_EQ_I((int)s->ms, 0);
    CHECK(s->snr_db10 == SUP_NA && s->avg_db10 == SUP_NA && s->best_db10 == SUP_NA && s->margin_db10 == SUP_NA);
}

/* full: avg, fit and level measured too (V.34's receiver); margin always */
static void in_data(const char *who, const v90m_t *m, unsigned rungs, int full)
{
    const sup_meas_t *s = &v90m__sup(m)->m;
    show(who, s);
    CHECK_EQ_I(s->phase, SUP_PH_DATA);
    CHECK_EQ_I(s->rungs, rungs);
    CHECK(s->snr_db10 > 0 && s->snr_db10 <= 600);
    CHECK(s->margin_db10 != SUP_NA && s->margin_db10 > 0);
    CHECK(s->tx_bps > 0 && s->rx_bps > 0);
    CHECK_EQ_I(s->evid & (SUP_EV_STEP | SUP_EV_COLLAPSE | SUP_EV_DEAD | SUP_EV_LOST), 0);
    if (full) {
        CHECK(s->avg_db10 > 0 && s->level_db10 != SUP_NA && s->fit_bps100 > 0);
        CHECK(s->step_db10 > -SUP_STEP_DB10 && s->step_db10 < SUP_STEP_DB10);
    }
}

static void call(const char *name, unsigned mods, v90m_conn conn, unsigned rungs_a, int full_a, unsigned rungs_b, int full_b)
{
    static cpair_t p;
    bearer_cfg bc;
    printf("%s\n", name);
    bearer_cfg_clear(&bc);
    bc.noise_a = bc.noise_b = 20;
    if (cp_init(&p, mods, mods, conn, &bc)) { CHECK(0); return; }
    none_yet(p.a.m); none_yet(p.b.m);
    while (p.t_data < 0 && p.k < 8000L * 40) if (!cp_step(&p)) break;
    CHECK(p.t_data >= 0);
    if (!run_to(&p, p.t_data + 8000L * 5)) CHECK(0);
    in_data("answerer", p.a.m, rungs_a, full_a);
    in_data("caller", p.b.m, rungs_b, full_b);
    cp_free(&p);
}

/* V.34: the best from 20 s; a 10 dB step in the noise the answerer hears;
 * the host's reports */
static void v34_events(void)
{
    static cpair_t p;
    bearer_cfg bc;
    const sup_meas_t *s;
    long k, k_step = -1, step_at = -1, gap_from = -1, gap_to = -1, hint_from = -1, hint_to = -1;
    int best5, best25, step_max = 0, avg_before;
    printf("v34 events\n");
    bearer_cfg_clear(&bc);
    bc.noise_a = bc.noise_b = 20;
    if (cp_init(&p, V90M_MOD_V34, V90M_MOD_V34, V90M_CONN_V34, &bc)) { CHECK(0); return; }
    s = &v90m__sup(p.a.m)->m;
    while (p.t_data < 0 && p.k < 8000L * 40) if (!cp_step(&p)) break;
    CHECK(p.t_data >= 0);
    run_to(&p, p.t_data + 8000L * 5);  best5 = s->best_db10;
    run_to(&p, p.t_data + 8000L * 25); best25 = s->best_db10;
    printf("  best 5 s into data mode %d, 25 s in %d (avg %d)\n", best5, best25, s->avg_db10);
    CHECK_EQ_I(best5, SUP_NA); CHECK(best25 > 0 && best25 >= s->avg_db10);
    /* the host's reports, each seen for a second from the next tick */
    k = p.k;
    CHECK_EQ_I(v90m_line_gap(p.a.m, (uint32_t)p.k, 80), V90M_OK);
    while (p.k < k + 8000L * 2 && cp_step(&p)) {
        if (s->evid & SUP_EV_HOST_GAP) { if (gap_from < 0) gap_from = p.k - k; gap_to = p.k - k; }
    }
    k = p.k;
    CHECK_EQ_I(v90m_line_hint(p.a.m, 0, (uint32_t)p.k), V90M_OK);
    while (p.k < k + 8000L * 2 && cp_step(&p)) {
        if (s->evid & SUP_EV_HOST_SLIP) { if (hint_from < 0) hint_from = p.k - k; hint_to = p.k - k; }
    }
    printf("  host gap seen %ld..%ld samples after it, hint %ld..%ld\n", gap_from, gap_to, hint_from, hint_to);
    CHECK(gap_from >= 0 && gap_from <= SUP_TICK && gap_to >= 7900 && gap_to <= 8000 + 2 * SUP_TICK);
    CHECK(hint_from >= 0 && hint_from <= SUP_TICK && hint_to >= 7900 && hint_to <= 8000 + 2 * SUP_TICK);
    /* a hole: 40 ms of silence into the answerer */
    {
        long h0 = -1, h1 = -1, k0;
        int hole_ms = -1, since_max = -1;
        run_to(&p, p.k + 8000L * 2);
        k0 = p.k;
        while (p.k < k0 + 8000L * 3 && cp_step(&p)) {
            if (p.k < k0 + 320) p.a_rx = 0;
            if (s->evid & SUP_EV_HOLE) { if (h0 < 0) h0 = p.k - k0; h1 = p.k - k0; }
            if (s->since_hole_ms == 0 && s->hole_ms != SUP_NONE_MS) hole_ms = s->hole_ms;     /* (its length so far) */
            if (s->since_hole_ms != SUP_NONE_MS && s->since_hole_ms > since_max) since_max = s->since_hole_ms;
        }
        printf("  40 ms of silence: hole seen %ld..%ld samples after it began, hole_ms %d, since_hole_ms up to %d\n",
               h0, h1, hole_ms, since_max);
        /* seen within the hole; for a second from its end (320, and the
         * receiver's smoothed level a few symbols behind) */
        CHECK(h0 >= 80 && h0 <= 320);
        CHECK(h1 >= 320 + 8000 - SUP_TICK && h1 <= 320 + 8000 + 2 * SUP_TICK);
        CHECK(hole_ms >= 20 && hole_ms <= 60);
        CHECK(since_max >= 2800);
    }
    /* the step */
    run_to(&p, p.k + 8000L * 3);
    avg_before = s->avg_db10;
    k_step = p.k;
    p.line.c.noise_a *= 10;                     /* +20 dB: the codec's own noise is most of it */
    while (p.k < k_step + 8000L * 3 && cp_step(&p)) {
        if (s->step_db10 > step_max) step_max = s->step_db10;
        if ((s->evid & SUP_EV_STEP) && step_at < 0) step_at = p.k - k_step;
    }
    printf("  noise +20 dB: avg %d before, %d 3 s after; step seen %ld samples after, at most %d\n",
           avg_before, s->avg_db10, step_at, step_max);
    CHECK(step_at > 0 && step_at <= 8000);
    CHECK(step_max >= SUP_STEP_DB10);
    CHECK_EQ_I(s->evid & SUP_EV_STEP, 0);          /* a second after the mean settled */
    cp_free(&p);
}

int main(void)
{
    db32();
    call("v34", V90M_MOD_V34, V90M_CONN_V34, RUNGS_V34, 1, RUNGS_V34, 1);
    call("v90", V90M_MOD_V90 | V90M_MOD_V34, V90M_CONN_V90, RUNGS_V34, 1, RUNGS_V34, 0);
    call("v32bis", V90M_MOD_V32BIS | V90M_MOD_V22, V90M_CONN_V32BIS, RUNGS_V34, 0, RUNGS_V34, 0);
    v34_events();
    T_REPORT("sup");
}
