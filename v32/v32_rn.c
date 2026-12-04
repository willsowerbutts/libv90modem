/* V.32bis rate renegotiation (8), either mode, either role, and data mode's
 * decisions (the policy hook of v32.h).
 *
 *   initiating (8.1)   preamble 56 + 8 T, R4 ......... (R5 read, R4 >= 64 T) E, B1 24 T, data
 *   responding (8.2)   (preamble heard, R4 read) preamble 56 + 8 T, R5 64 T, E, B1 24 T, data
 *
 * The preamble is AA then CC from the calling modem, AC then CA from the
 * answering one; the far one is found by its phase reversal (the answering
 * receiver's 1800 Hz detector, the calling receiver's AC detector, v32_rx.c),
 * which a retrain's AA or AC does not have before 128 T. Each end clamps 104
 * from the far preamble until 24 T after the far E, and sends data again 24 T
 * after its own E. Both ends beginning at once (8.1's parenthesis) is the
 * same exchange with two R4s: each reads the other's as its R5.
 *
 * Every decision to begin one (or to retrain, or give up) is the policy's,
 * asked every 10 ms of data mode (v32rn_watch); the far end's requests are
 * followed whatever it says.
 */
#include <stddef.h>
#include "v32_priv.h"
#include "probe.h"

/* ---------------- helpers ---------------- */

static int far_pre(const v32_t *m) { return m->call ? m->rx.ac_rev != 0 : m->rx.rev_count != 0; }
static void far_pre_clear(v32_t *m) { if (m->call) m->rx.ac_rev = 0; else m->rx.rev_count = 0; }
/* 7.1 / 7.2: the far end's AC or AA for more than 128 T asks for a retrain */
static int far_retrain(const v32_t *m) { return (m->call ? m->rx.ac_pure : m->rx.pure_run) > 2 * 128 + 16; }

/* round trip, samples, as the start-up measured it (less the far end's 64 T) */
static uint32_t rtd(const v32_t *m)
{
    int32_t t = (m->call ? m->nt : m->mt) - SYM2SAMP(64);
    return t > 0 ? (uint32_t)t : 0;
}

/* the receiver, trained, reads rate signals again from the next symbol */
static void rate_search(v32rx_t *r)
{
    v32rx_set_mode(r, V32_RX_DD4);
    r->frame_bit = -1; r->nbits = 0; r->bits = 0;
    r->rate_word = 0; r->rate_seen = 0; r->e_word = 0;
}

static int top_rate(unsigned rates)
{
    int k, top = -1;
    for (k = 0; k < V32_NRATES; k++) if (rates & (1u << k)) top = k;
    return top;
}

/* the highest rate of `have` whose threshold (v32_rate_mse) an error of mse
 * meets with 3 dB times `room` to spare; the lowest of have when none does
 * (-1: have is empty) */
static int fit_rate(unsigned have, int32_t mse, int room)
{
    int k, top = -1, low = -1;
    for (k = 0; k < V32_NRATES; k++)
        if (have & (1u << k)) {
            if (low < 0) low = k;
            if (((int64_t)mse << room) <= v32_rate_mse[k]) top = k;
        }
    return top >= 0 ? top : low;
}

/* 10 log10(a / b), a >= b > 0, in tenths of a dB, 0 .. 600 */
static int32_t db10_fine(int64_t a, int64_t b)
{
    int32_t d = 0;
    while (b * 10 <= a && d < 600) { b *= 10; d += 100; }
    while (b * 161 / 128 <= a && d < 600) { b = b * 161 / 128; d += 10; }     /* 1 dB */
    while (b * 16765 / 16384 <= a && d < 600) { b = b * 16765 / 16384; d++; } /* 0.1 dB */
    return d;
}

/* 0.1 dB from mse up to the threshold thr: below 0 (by 0.1 dB at least) when over it */
static int32_t margin_db10(int32_t mse, int32_t thr)
{
    int32_t d;
    if (mse < 1) mse = 1;
    if (mse <= thr) return db10_fine(thr, mse);
    d = db10_fine(mse, thr);
    return d > 0 ? -d : -1;
}

/* What the policy may ask for. Both ends known to have (a drop): ours
 * within the far end's own rate signal (calling, the answerer's R1, its
 * rates as enabled; answering, the caller's R2, which also left out what
 * its receiver did not take then: R2 is a subset of what it has). For a
 * raise: ours, calling within R1 (an answerer cannot know what its caller
 * has above R2; the far R5 says). With a V.32 peer 4800 alone; the rate in
 * use always. */
static unsigned rates_both(const v32_t *m)
{
    unsigned a = m->cfg.rates;
    if (m->call) { if (m->r1_word) a &= v32_word_rates(m->r1_word); }
    else if (m->r2_rates) a &= m->r2_rates;
    if (m->v32_only) a &= V32_R4800;
    return a | (m->rate >= 0 ? 1u << m->rate : 0u);
}

static unsigned rates_try(const v32_t *m)
{
    unsigned a = m->cfg.rates;
    if (m->call && m->r1_word) a &= v32_word_rates(m->r1_word);
    if (m->v32_only) a &= V32_R4800;
    return a | (m->rate >= 0 ? 1u << m->rate : 0u);
}

/* the far preamble suspected (the answerer's 1800 Hz detector or the
 * caller's AC detector has a run going): the receiver holds its data bits
 * back, so that the preamble's symbols decoded as data never reach the
 * host; once it is heard they are cut where it began (cut_at_preamble),
 * and once the run has been gone 2 ms they are all delivered. From the
 * run's first half symbol: waiting for 2, 4 or 6 symbols of it let
 * preamble symbols through (test_caller, measured); on data the runs start
 * some 3 to 8 times a second and each costs only that delay (test_soak) */
static void suspect(v32_t *m)
{
    v32rx_t *r = &m->rx;
    if ((m->call ? r->ac_run : r->tone_run) > 0) {
        m->hold_quiet = 0;
        if (!r->hold) v32rx_hold(r);
    } else if (r->hold && ++m->hold_quiet > (int)MS(2)) v32rx_release(r);
}

/* The far preamble heard: what the receiver held is cut where the preamble
 * began. Its reversal (the first CC or CA symbol's pulse centre at our
 * input, from the detector's time less its latency) is 56 T after the
 * preamble's first symbol; a symbol whose centre came before that is data,
 * and its bits were decided V32_RX_DLY (V32_RX_DLY_VIT at the trellis
 * rates) samples later. */
static void cut_at_preamble(v32_t *m)
{
    v32rx_t *r = &m->rx;
    uint32_t rev = m->call ? r->ac_rev_t - V32_AC_LAT : r->rev_t - RX_REV_LAT;
    uint32_t start = rev - (uint32_t)SYM2SAMP(56) - (uint32_t)SYM2SAMP(1) / 2;
    v32rx_cut(r, start + (r->rate ? V32_RX_DLY_VIT : V32_RX_DLY));
}

/* our preamble (8): AA / AC for 56 T, then CC / CA */
static void preamble(v32_t *m)
{
    v32_go(m, V32S_RN_PRE1);
    v32tx_set_mode(&m->tx, m->call ? V32_TX_AA : V32_TX_AC);
}

static void e_begin(v32_t *m)
{
    v32_go(m, V32S_RN_E);
    m->tx.rword = (uint16_t)(v32_rate_word(m->rn_rate >= 0 ? 1u << m->rn_rate : 0) | V32_RW_E);
}

/* both rate signals known: the highest rate common to them (-1: none, or one
 * of them calling for a cleardown: 8 Note 2) */
static void common_rate(v32_t *m)
{
    m->rn_rate = top_rate(v32_word_rates(m->r4_word) & v32_word_rates(m->r5_word));
}

/* 8.1: ours, R4 up to `rate`. Refused (-1) when no rate of R4 is one the
 * far end's own rate signal had (R1 calling, R2 answering): that exchange
 * could only end in 8 Note 2's cleardown */
static int begin(v32_t *m, int rate, int why)
{
    unsigned r4;
    if (m->state != V32S_DATA || !m->connected || m->retraining || m->rn || m->v32_only || rate < 0) return -1;
    if (rate >= V32_NRATES) rate = V32_NRATES - 1;
    r4 = m->cfg.rates & ((2u << rate) - 1);
    if (!(r4 & rates_both(m))) return -1;
    m->rn = 1; m->rn_init = 1; m->rn_why = why; m->rn_heard = 0; m->rn_failed = 0;
    m->rn_from = m->rate; m->rn_t0 = m->nsamp;
    m->reneg_ours++;
    m->rx_e_seen = 0;
    m->r4_word = v32_rate_word(r4); m->r5_word = 0; m->rn_rate = -1;
    m->tx_ready = 0;                                    /* 106 OFF; 104 stays until the far preamble */
    far_pre_clear(m);
    preamble(m);
    return 0;
}

/* ---------------- the modem's side ---------------- */

void v32rn_init(v32_t *m)
{
    m->rn = 0; m->rn_init = 0; m->rn_why = V32_WHY_FAR; m->rn_heard = 0; m->rn_from = -1; m->rn_t0 = 0;
    m->renegotiations = 0; m->reneg_ours = 0; m->reneg_deaf = 0; m->rn_failed = 0;
    m->r4_word = m->r5_word = 0; m->rn_rate = -1; m->mse_data = 0;
    m->policy = NULL; m->policy_ctx = NULL;
    v32pol_init(&m->pol);
    m->pol_div = (int)MS(10); m->data_ms = 0; m->mse_avg = 0;
    m->pol_ev = V32_PEV_NONE; m->pol_ev_from = -1; m->pol_ev_far = 0; m->pol_ev_why = V32_WHY_FAR;
    m->hold_quiet = 0;
}

int v32_renegotiate(v32_t *m, int rate) { return begin(m, rate, V32_WHY_OURS); }

void v32_set_policy(v32_t *m, v32_policy_fn fn, void *ctx)
{
    m->policy = fn; m->policy_ctx = fn ? ctx : NULL;
}

int v32rn_heard(v32_t *m)
{
    if (m->v32_only) return 0;                         /* (V.32 has no section 8) */
    if (!far_pre(m)) { suspect(m); return 0; }
    /* 8.2: clamp 104 (what the receiver held of the preamble is dropped), read R4 */
    m->rn = 1; m->rn_init = 0; m->rn_why = V32_WHY_FAR; m->rn_heard = 1; m->rn_failed = 0;
    m->rn_from = m->rate; m->rn_t0 = m->nsamp;
    m->renegotiations++; m->reneg_deaf = 0;           /* (it renegotiates: ours may be answered after all) */
    m->rx_ready = 0; m->rx_e_seen = 0;
    m->r4_word = m->r5_word = 0; m->rn_rate = -1;
    cut_at_preamble(m);
    rate_search(&m->rx);
    v32_go(m, V32S_RN_HEARD);
    return 1;
}

void v32rn_watch(v32_t *m)
{
    v32rx_t *r = &m->rx;
    v32_meas x;
    v32_act a;
    int why;
    /* the error before a far preamble began (R5 is made of it) */
    if ((m->call ? r->ac_run : r->tone_run) == 0) m->mse_data = r->mse;
    if (--m->pol_div > 0) return;
    m->pol_div = (int)MS(10);
    m->data_ms += 10;
    if (m->mse_avg == 0) m->mse_avg = r->mse > 0 ? r->mse : 1;
    else m->mse_avg += (r->mse - m->mse_avg) >> 4;
    if (m->cfg.no_auto_retrain) { m->pol_ev = V32_PEV_NONE; return; }
    x.ms = m->data_ms;
    x.rate = m->rate;
    x.rates = rates_both(m);
    x.rates_up = rates_try(m);
    x.mse = r->mse;
    x.mse_avg = m->mse_avg;
    x.margin_db10 = margin_db10(r->mse, v32_retrain_mse[m->rate]);
    x.fit = fit_rate(x.rates, m->mse_avg, 0);
    x.fit3 = fit_rate(x.rates_up, m->mse_avg, 1);
    x.can_reneg = !m->v32_only && !m->reneg_deaf;
    x.ev = m->pol_ev; x.ev_from = m->pol_ev_from; x.ev_far = m->pol_ev_far; x.ev_why = m->pol_ev_why;
    m->pol_ev = V32_PEV_NONE;
    a = m->policy ? m->policy(m->policy_ctx, &x) : v32_policy_default(&m->pol, &x);
    why = a.why == V32_WHY_RX_ERRORS ? V32_WHY_RX_ERRORS : V32_WHY_OURS;
    /* (the cause: callev.h's CEV_OF(why), why + 1 for these two; up a raise's) */
    if (a.op == V32_ACT_RENEG)
        supnote(&m->note, a.rate > m->rate ? SUPR_V32_UP : SUPR_V32_DROP, a.rate > m->rate ? SUPA_RATE_UP
                : a.rate == m->rate ? SUPA_RENEG_SAME : SUPA_RATE_DOWN, a.rate > m->rate ? 8 : why + 1,
                a.rate >= 0 && a.rate < V32_NRATES ? V32_BITRATE(a.rate) : 0);
    else if (a.op == V32_ACT_RETRAIN) supnote(&m->note, SUPR_V32_RETRAIN, SUPA_RETRAIN, why + 1, 0);
    else if (a.op == V32_ACT_GIVE_UP) supnote(&m->note, SUPR_V32_GIVE_UP, SUPA_GIVE_UP, why + 1, 0);
    switch (a.op) {
    case V32_ACT_RENEG:
        /* not begun: the policy hears of it at its next call */
        if (begin(m, a.rate, why) < 0) {
            m->pol_ev = V32_PEV_REFUSED; m->pol_ev_from = m->rate; m->pol_ev_far = 0; m->pol_ev_why = why;
        }
        break;
    case V32_ACT_RETRAIN:
        v32_restart(m, why);
        break;
    case V32_ACT_GIVE_UP:
        v32_fail(m, V32_ERR_CARRIER);
        break;
    default:
        break;
    }
}

void v32rn_tx(v32_t *m)
{
    v32tx_t *t = &m->tx;
    switch (m->state) {
    case V32S_RN_PRE1:
        if (m->seg >= 56) { v32_go(m, V32S_RN_PRE2); v32tx_set_mode(t, m->call ? V32_TX_CC : V32_TX_CA); }
        break;
    case V32S_RN_PRE2:
        if (m->seg >= 8) {
            /* 8: the rate signal with the scrambler from zero, the
             * differential encoder from the preamble's last symbol */
            v32_go(m, m->rn_init ? V32S_RN_R4 : V32S_RN_R5);
            t->scr.reg = 0;
            t->rword = m->rn_init ? m->r4_word : m->r5_word;
            v32tx_set_mode(t, V32_TX_RATE);
        }
        break;
    case V32S_RN_R4:
        /* 8.1: once R5 is read and R4 has gone on 64 T, complete the
         * current sequence, then E naming the highest rate common to both */
        if (m->r5_word && m->seg >= 64 && t->rbit == 0) e_begin(m);
        break;
    case V32S_RN_R5:
        /* 8.2: R5 for 64 T, then E */
        if (m->seg >= 64 && t->rbit == 0) e_begin(m);
        break;
    case V32S_RN_E:
        if (m->rn_rate < 0) {
            /* Note 2 of 8: nothing in common, E repeated for 64 T or more, then a cleardown */
            if (m->seg >= 64 && t->rbit == 0) v32_fail(m, V32_ERR_NO_RATE);
        } else if (m->seg >= 8) {
            /* ones at the new rate for 24 T, the encoder's delay elements from zero */
            v32_go(m, V32S_RN_B1);
            m->rate = m->rn_rate;
            t->rate = m->rate;
            v32tx_set_mode(t, V32_TX_ONES);
        }
        break;
    case V32S_RN_B1:
        if (m->seg >= 24) {
            v32_go(m, V32S_DATA);
            v32tx_set_mode(t, V32_TX_DATA);
            m->tx_ready = 1;
        }
        break;
    default:
        break;
    }
}

void v32rn_rx(v32_t *m)
{
    v32rx_t *r = &m->rx;
    uint32_t t = m->nsamp - m->rn_t0;
    /* (a retrain from here, ours or the far end's, ends one of ours as a
     * failure: v32_restart) */
    if (far_retrain(m)) { v32_restart(m, V32_WHY_FAR); return; }
    if (t > T_RN + rtd(m)) { v32_restart(m, V32_WHY_OURS); return; }
    switch (m->state) {
    case V32S_RN_HEARD:
        if (r->mode == V32_RX_DD4 && r->rate_seen >= 2) {
            /* R4: 106 OFF, our preamble, then R5 (8.2): the rate we want
             * and all lower rates we have, whatever R4 says. The rate we
             * want is what our receiver's error in data mode allows, but
             * never below the lowest rate of R4 we have, so that a rate in
             * common is never lost to our error (8 Note 2's cleardown is
             * for nothing in common) */
            unsigned low = m->cfg.rates & v32_word_rates(r->rate_word);
            int top = fit_rate(m->cfg.rates, m->mse_data, 0), k;
            for (k = 0; k < V32_NRATES && !(low & (1u << k)); k++) ;
            if (k < V32_NRATES && k > top) top = k;
            m->r4_word = r->rate_word;
            m->r5_word = v32_rate_word(top < 0 ? 0 : m->cfg.rates & ((2u << top) - 1));
            common_rate(m);
            m->tx_ready = 0;
            preamble(m);
        }
        break;
    case V32S_RN_PRE1: case V32S_RN_PRE2: case V32S_RN_R4:
        if (!m->rn_init) break;
        if (!m->rn_heard) {
            /* 8.1: the far preamble: clamp 104 (what the receiver held of
             * it dropped), read R5 (or, both ends having begun, the far
             * end's R4) */
            if (far_pre(m)) { m->rn_heard = 1; m->rx_ready = 0; cut_at_preamble(m); rate_search(r); }
            else if (t > T_RN_ANS + rtd(m)) v32_restart(m, V32_WHY_OURS);    /* unanswered (8 Note 3) */
            else suspect(m);
        } else if (!m->r5_word && r->mode == V32_RX_DD4 && r->rate_seen >= 2) {
            m->r5_word = r->rate_word;
            common_rate(m);
        }
        break;
    default:
        break;
    }
}

void v32rn_tail(v32_t *m)
{
    v32rx_t *r = &m->rx;
    if (m->rn && m->rn_heard && r->e_word && !m->rx_e_seen && m->state != V32S_FAILED) {
        /* 8.1, 8.2: the far E: data at its rate, 104 unclamped after 24 T */
        m->rx_e_seen = 1;
        if (r->mode == V32_RX_DATA) r->clamp = 24;
        else if (m->state == V32S_DATA) v32_fail(m, V32_ERR_NO_RATE);    /* E naming no rate, ours sent */
    }
    if (!m->rx_ready && r->mode == V32_RX_DATA && r->clamp == 0) m->rx_ready = 1;
    if (m->tx_ready && m->rx_ready && m->state == V32S_DATA && (!m->connected || m->retraining || m->rn)) {
        if (m->rn || m->retraining) {
            m->pol_ev = m->rn ? V32_PEV_RENEG : m->rn_failed ? V32_PEV_RN_FAILED : V32_PEV_RETRAIN;
            m->pol_ev_from = m->rn_from; m->pol_ev_why = m->rn_why;
            m->pol_ev_far = m->rn ? !m->rn_init : !m->rn_failed && m->rt_why == V32_WHY_FAR;
        }
        m->connected = 1; m->retraining = 0; m->rn = 0; m->rn_failed = 0;
        m->bitrate = V32_BITRATE(m->rate);
        m->pw_data = r->pw_raw;
        m->mse_avg = 0;
        m->hold_quiet = 0;
        far_pre_clear(m);
    }
}

/* ---------------- the default policy ---------------- */

void v32pol_init(v32pol_t *p)
{
    p->bad = 0; p->up_run = 0; p->good = 0; p->auto_rt = 0;
    p->hold_ms = V32POL_HOLD0_MS; p->hold_until = V32POL_HOLD0_MS;
    p->raised_at = 0; p->asked = -1;
}

/* no raise for the hold-off from now */
static void hold(v32pol_t *p, uint32_t ms)
{
    if ((int32_t)(ms + p->hold_ms - p->hold_until) > 0) p->hold_until = ms + p->hold_ms;
}

/* a raise of ours that did not hold: the hold-off doubles */
static void raise_failed(v32pol_t *p, uint32_t ms)
{
    p->hold_ms = p->hold_ms * 2 > V32POL_HOLD_MAX_MS ? V32POL_HOLD_MAX_MS : p->hold_ms * 2;
    p->hold_until = ms + p->hold_ms;
    p->raised_at = 0;
}

/* reception too poor and no renegotiation down to make: a retrain (7), or,
 * the fourth of ours with no good minute between, the end */
static v32_act retrain_or_end(v32pol_t *p)
{
    v32_act a;
    a.rate = -1; a.why = V32_WHY_RX_ERRORS;
    if (p->auto_rt >= V32POL_RT_MAX) { a.op = V32_ACT_GIVE_UP; return a; }
    p->auto_rt++; p->good = 0;
    a.op = V32_ACT_RETRAIN;
    return a;
}

v32_act v32_policy_default(void *ctx, const v32_meas *x)
{
    v32pol_t *p = ctx;
    v32_act a;
    int k;
    a.op = V32_ACT_NONE; a.rate = -1; a.why = V32_WHY_OURS;
    if (x->ev != V32_PEV_NONE) {
        /* a raise of ours still being judged (30 s) that this undoes */
        int judged = p->raised_at && x->ms - p->raised_at < V32POL_JUDGE_MS;
        int raising = p->asked >= 0;
        p->bad = 0; p->up_run = 0; p->asked = -1;
        if (raising && x->ev == V32_PEV_RENEG && !x->ev_far) {
            /* our raise: refused by the far R5 (8 Note 1) is a failed one */
            if (x->rate <= x->ev_from) raise_failed(p, x->ms);
            else { p->raised_at = x->ms ? x->ms : 1; p->hold_until = x->ms + p->hold_ms; }
        } else if (x->ev == V32_PEV_RN_FAILED) {
            /* ours ended in a retrain (8 Note 3; can_reneg is 0 from now):
             * a raise failed; a drop is counted as the retrain it became */
            if (raising || judged) raise_failed(p, x->ms); else { p->raised_at = 0; hold(p, x->ms); }
            if (x->ev_why == V32_WHY_RX_ERRORS) { p->auto_rt++; p->good = 0; }
        } else if (x->ev == V32_PEV_REFUSED) {
            /* not begun: a raise as a failed one; a drop becomes a retrain */
            if (raising) raise_failed(p, x->ms);
            else if (x->ev_why == V32_WHY_RX_ERRORS) return retrain_or_end(p);
        } else if (x->ev == V32_PEV_RETRAIN || x->rate < x->ev_from) {
            /* a drop, or a retrain (either end's): no raise for a while; a
             * raise of ours undone within 30 s failed */
            if (judged) raise_failed(p, x->ms); else { p->raised_at = 0; hold(p, x->ms); }
        }
    }
    /* a raise that has held: the hold-off halves */
    if (p->raised_at && x->ms - p->raised_at >= V32POL_JUDGE_MS) {
        p->raised_at = 0;
        p->hold_ms = p->hold_ms / 2 < V32POL_HOLD0_MS ? V32POL_HOLD0_MS : p->hold_ms / 2;
    }
    /* reception too poor for the rate (leaky, as long as it lasts) */
    if (x->margin_db10 < 0) p->bad++;
    else {
        if (p->bad > 0) p->bad--;
        if (p->auto_rt > 0 && ++p->good > V32POL_FORGIVE) { p->auto_rt--; p->good = 0; }
    }
    if (p->bad > V32POL_BAD_TICKS) {
        p->bad = 0; p->up_run = 0;
        if (p->raised_at && x->ms - p->raised_at < V32POL_JUDGE_MS) raise_failed(p, x->ms);
        else hold(p, x->ms);
        /* three retrains of ours already (renegotiations down that ended in
         * one included) with no good minute between: the line is given up,
         * even with a lower rate left to try */
        if (p->auto_rt >= V32POL_RT_MAX) { a.op = V32_ACT_GIVE_UP; a.why = V32_WHY_RX_ERRORS; return a; }
        /* down to what the line carries now, a rate both ends have, one
         * lower at least */
        k = x->fit;
        if (k >= x->rate) for (k = x->rate - 1; k >= 0 && !(x->rates & (1u << k)); k--) ;
        if (x->can_reneg && k >= 0 && k < x->rate && (x->rates & (1u << k))) {
            a.op = V32_ACT_RENEG; a.rate = k; a.why = V32_WHY_RX_ERRORS;
            return a;
        }
        /* none lower in common, or the far end does not renegotiate */
        return retrain_or_end(p);
    }
    /* room for a higher rate, 3 dB to spare, for 10 s, past the hold-off */
    if (x->can_reneg && x->fit3 > x->rate && (int32_t)(x->ms - p->hold_until) >= 0) {
        if (++p->up_run >= V32POL_UP_TICKS) {
            p->up_run = 0;
            p->asked = x->fit3;
            a.op = V32_ACT_RENEG; a.rate = x->fit3;
            return a;
        }
    } else p->up_run = 0;
    return a;
}

int v32_snr_db10(const v32_t *m, int32_t mse)
{
    /* the mean power of the points of each rate, signal space units squared
     * (v32/test/test_code); 4096 = one unit squared, as v32rx_t.mse */
    static const int pw[V32_NRATES] = { 40, 40, 40, 42, 41 };
    int v;
    if (m->rate < 0) return -1;
    v = probe_db10_32((uint32_t)pw[m->rate] * 4096, (uint32_t)(mse > 0 ? mse : 1));
    return v < 0 ? 0 : v > 600 ? 600 : v;
}

int v32_margin_db10(const v32_t *m, int32_t mse)
{
    return m->rate < 0 ? 0 : (int)margin_db10(mse, v32_retrain_mse[m->rate]);
}
