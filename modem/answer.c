#include <string.h>
#include "ans_scheme.h"
#include "clock.h"
#include "pcmenc.h"
#include "../v90/v90_pcm.h"

/* The answering modem: init, V.8, the dispatch to the scheme of the phase
 * (modem/ans_scheme.h), the end of a call and the backstop of the phases.
 * The schemes: modem/ans_legacy.c, ans_v90.c, ans_v34.c, ans_x2.c,
 * ans_k56.c, ans_hst.c, ans_qc.c. */

#define MS(ms) ((int32_t)(ms) * 8)

/* answer_cfg.modes: every ANS_MODE_* is one bit of its own, above the
 * V8_MOD_* bits (the low 16): their sum is their OR only when no two share
 * a bit. A new one goes in both lists. */
#define ANS_MODES_OR (ANS_MODE_V90 | ANS_MODE_V92 | ANS_MODE_BELL103 | ANS_MODE_BELL212A | ANS_MODE_X2 | ANS_MODE_K56 \
                      | ANS_MODE_HST | ANS_MODE_HST_LINKED | ANS_MODE_V34_TX_CAP | ANS_MODE_K56_V2_ONLY | ANS_MODE_K56_V1 \
                      | ANS_MODE_NO_QC | ANS_MODE_X2_SERVER_RT | ANS_MODE_X2_ALAW | ANS_MODE_HST_XID | ANS_MODE_V34_NO_3429)
#define ANS_MODES_SUM ((unsigned long long)ANS_MODE_V90 + ANS_MODE_V92 + ANS_MODE_BELL103 + ANS_MODE_BELL212A + ANS_MODE_X2 \
                       + ANS_MODE_K56 + ANS_MODE_HST + ANS_MODE_HST_LINKED + ANS_MODE_V34_TX_CAP + ANS_MODE_K56_V2_ONLY \
                       + ANS_MODE_K56_V1 + ANS_MODE_NO_QC + ANS_MODE_X2_SERVER_RT + ANS_MODE_X2_ALAW + ANS_MODE_HST_XID \
                       + ANS_MODE_V34_NO_3429)
typedef char ans_modes_distinct[ANS_MODES_SUM == ANS_MODES_OR && !(ANS_MODES_OR & 0xFFFFu) ? 1 : -1];
/* The backstop of the phases before data mode (spec D5), above the limits
 * of their engines: a phase that runs longer ends the call. Far above a
 * normal Phase 2 (3 to 5 s), and the inner limits fire first. */
#define P2_BACKSTOP_MS 30000 /* ANS_P2, ANS_RETRAIN, V.34's Phase 2 within ANS_V34 */
#define P3_BACKSTOP_MS 60000 /* ANS_P3, ANS_P3X */

/* INFO0d maximum digital modem transmit power: -0.5 dBm0 - 0.5 dB * code;
 * 23 (ANS_MAX_TX_CODE) is the -12 dBm0 of the public network rules. A run
 * time setting now (answer_cfg.max_tx_code); V90_MAX_TX_CODE remains as the
 * compile-time default of that setting. */
#ifndef V90_MAX_TX_CODE
#define V90_MAX_TX_CODE ANS_MAX_TX_CODE
#endif

static int16_t tick_ended(answer_t *a, int16_t rx) { (void)a; (void)rx; return 0; }
/* ANS_FAILED: between engines for the echo delay */
static const ans_scheme_t ans_ended = { tick_ended, NULL, NULL, NULL, NULL, NULL, ans_mod_echo_delay, 0 };

/* the phase table: the scheme of each phase */
static const ans_scheme_t *const phase_scheme[] = {
    [ANS_V8] = &ans_v8, [ANS_V8BIS] = &ans_v8bis,
    [ANS_V22] = &ans_legacy, [ANS_V21] = &ans_legacy, [ANS_V23] = &ans_legacy, [ANS_V32_SIL] = &ans_legacy, [ANS_V32] = &ans_legacy,
    [ANS_P2] = &ans_p2, [ANS_RETRAIN] = &ans_p2,
    [ANS_P3] = &ans_v90, [ANS_V90] = &ans_v90,
    [ANS_P3X] = &ans_v92, [ANS_V92] = &ans_v92,
    [ANS_V34] = &ans_v34, [ANS_X2] = &ans_x2,
    [ANS_K56] = &ans_k56, [ANS_K56RT] = &ans_k56rt,
    [ANS_HST_WAIT] = &ans_hst, [ANS_HST] = &ans_hst,
    [ANS_QC] = &ans_qc,
    [ANS_FAILED] = &ans_ended
};
/* one row per phase: a new last phase without its row fails to compile */
typedef char phase_scheme_rows[sizeof phase_scheme / sizeof phase_scheme[0] == ANS_NPHASES ? 1 : -1];

void ans_enter(answer_t *a, ans_phase p) { a->phase = p; a->s = phase_scheme[p]; }

void ans_fail(answer_t *a, int why) { a->end = why; ans_enter(a, ANS_FAILED); a->connected = 0; a->t = 0; }
int ans_lost_or(const answer_t *a, int why) { return a->connected ? ANS_END_LOST : why; }
int ans_retrain_or(const answer_t *a, int why) { return a->connected && a->retraining ? ANS_END_RETRAIN_FAILED : ans_lost_or(a, why); }

void ans_rt_begin(answer_t *a, const rt_policy_t *p, int why)
{
    /* a start-up that never reached data mode made no connection, however
     * many retrains it took (V90M_END_FAILED) */
    if (ans_rt_full(a, p)) { ans_fail(a, a->connected ? ANS_END_RETRAIN_FAILED : ANS_END_FAILED); return; }
    ans_rt_count(a, why); a->rt_recent++; a->retraining = 1;
}

int ans_rt_full(const answer_t *a, const rt_policy_t *p) { return a->rt_recent >= p->limit; }

void ans_rt_count(answer_t *a, int why) { a->retrains++; callev_retrain(&a->ev, why); }

void ans_rt_data_tick(answer_t *a, const rt_policy_t *p)
{
    if (++a->rt_clock < MS(p->forget_ms)) return;
    a->rt_clock = 0;
    if (a->rt_recent > 0) a->rt_recent--;
}

/* the scheme whose figures (signal to noise, round trip, echo delay between
 * engines) are the modulation's */
static const ans_scheme_t *mod_scheme(int mod)
{
    switch (mod) {
    case ANS_MOD_V21: case ANS_MOD_V22: case ANS_MOD_V22BIS: case ANS_MOD_V32BIS:
    case ANS_MOD_BELL103: case ANS_MOD_BELL212A: case ANS_MOD_V23: return &ans_legacy;
    case ANS_MOD_V90: return &ans_v90;
    case ANS_MOD_V92: return &ans_v92;
    case ANS_MOD_V34: return &ans_v34;
    case ANS_MOD_X2:  return &ans_x2;
    case ANS_MOD_K56: return &ans_k56;
    case ANS_MOD_HST: return &ans_hst;
    default:          return NULL;
    }
}

int ans_mod_echo_delay(const answer_t *a)
{
    const ans_scheme_t *m = mod_scheme(a->modulation);
    return m && m->echo_delay ? m->echo_delay(a) : -1;
}

/* V.34's Phase 2 (its retrains' included) is a state of the V.34 engine
 * within ANS_V34: the backstop's clock starts where it begins */
static int v34_phase2(const answer_t *a) { return a->phase == ANS_V34 && a->v34.state == V34A_PHASE2; }

/* the backstop of the phase (spec D5), samples; 0 = none: data mode, and
 * the phases their engines alone bound (V.8, x2 and K56flex start-ups,
 * ANS_K56RT's K56_RT_MS, ANS_QC's short Phase 1: modem/qcd, 2 s and one
 * TONEq run) */
static int32_t phase_budget(const answer_t *a)
{
    switch (a->phase) {
    case ANS_P2: case ANS_RETRAIN: return MS(P2_BACKSTOP_MS);
    case ANS_P3: case ANS_P3X:     return MS(P3_BACKSTOP_MS);
    case ANS_V34:                  return v34_phase2(a) ? MS(P2_BACKSTOP_MS) : 0;
    default:                       return 0;
    }
}

/* x2 is offered with V.34 on a mu-law line (design "Calls made in the
 * design"; an A-law line gets V.34), and with ANS_MODE_X2_ALAW on an A-law
 * line as well (spec X4) */
static void x2_offer(answer_t *a)
{
    int on = (a->cfg.modes & ANS_MODE_X2) && (a->cfg.modes & V8_MOD_V34)
             && (!a->p2cfg.alaw || (a->cfg.modes & ANS_MODE_X2_ALAW));
    a->x2_offered = (uint8_t)((a->x2_offered & ANS_X2_UP31200) | (on ? ANS_X2_OFFERED : 0u));
    if (on) v8ans_offer_x2(&a->v8);
    else a->v8.x2_offer = 0;
}

/* K56flex is offered with V.34 on a mu-law line (k56 design, decision
 * 17), on an A-law line only with ANS_K56_OPT_ALAW (spec K7, its CL's law
 * octet then A-law): then V.8bis comes first. Settled before the first
 * sample. */
static void k56_offer(answer_t *a)
{
    a->k56_offered = (a->cfg.modes & ANS_MODE_K56) && (a->cfg.modes & V8_MOD_V34)
                     && (!a->p2cfg.alaw || (a->cfg.k56_opts & ANS_K56_OPT_ALAW));
    if (a->t != 0 || (a->phase != ANS_V8 && a->phase != ANS_V8BIS)) return;
    if (a->k56_offered) {
        v8bis_init(&a->u.v8b, ans_msg_amp(a), V8B_NS_DEFAULT | (a->p2cfg.alaw ? V8B_NS_ALAW : 0),
                   (a->cfg.modes & ANS_MODE_K56_V2_ONLY) ? V8B_VERS_2 : V8B_VERS_BOTH,
                   (a->cfg.modes & ANS_MODE_K56_V1) != 0);
        ans_enter(a, ANS_V8BIS);
    } else {
        ans_enter(a, ANS_V8);
    }
}

void answer_init(answer_t *a, const answer_cfg *cfg)
{
    v8_menu_t local;
    a->cfg = *cfg;
    local.call_function = V8_CALLF_DATA;
    local.modes = (uint16_t)cfg->modes;
    local.n_mod_octets = 3;
    local.has_pcm = (cfg->modes & ANS_MODE_V90) != 0;
    /* V.8 6.3: PCM rides on V.34, so the V.34 bit goes out with it; the
     * flag says whether V.34 itself may be selected as the data mode */
    local.pcm = !local.has_pcm ? 0 : (cfg->modes & V8_MOD_V34) ? V8_PCM_DIGITAL : (V8_PCM_DIGITAL | V8_PCM_NO_V34_DATA);
    if (local.has_pcm) local.modes |= V8_MOD_V34;
    a->echo_delay = 0; a->max_down = a->max_up = 0;
    v32_aadet_init(&a->aadet);
    a->p2cfg.tx_dbm0 = -12; a->p2cfg.max_tx_code = cfg->max_tx_code >= 1 && cfg->max_tx_code <= 31 ? cfg->max_tx_code : V90_MAX_TX_CODE; a->p2cfg.alaw = 0; a->p2cfg.io_delay = 0;
    /* the V.90 / V.92 upstream at 3000 and 3200, and 3429 (0.9.0, INFO0d bit
     * 40) but with ANS_MODE_V34_NO_3429 */
    a->p2cfg.up_sr_mask = (1 << 4) | (1 << 3) | ((cfg->modes & ANS_MODE_V34_NO_3429) ? 0 : 1 << 5);
    a->p2cfg.up_hi_carrier = (1 << 4) | (1 << 3);
    /* LAPM is echoed when the caller asks for it (V.8 6.4). Offering V.90 as
     * the digital modem only means something to the caller if we also say
     * that we sit on a digital connection (6.5, bit b7): a Conexant client
     * that got JM with "digital modem" but "analogue access" started V.34
     * (recorded on the box, 2026-11-15). */
    local.has_prot = 1; local.prot = V8_PROT_LAPM;
    local.has_access = local.has_pcm; local.access = local.has_pcm ? V8_ACC_DIGITAL : 0;
    v8ans_init(&a->v8, 8000, ans_msg_amp(a), &local);
    ans_enter(a, ANS_V8); a->t = 0; a->t_phase = 0; a->used_v8 = 0;
    a->connected = 0; a->modulation = ANS_MOD_NONE; a->bitrate = 0; a->rx_bitrate = 0; a->pcm = 0xFF; a->end = ANS_END_NONE; a->retrains = 0; a->retraining = 0; a->rt_recent = 0; a->rt_clock = 0;
    a->fbit = 1; a->cd_run = 0; a->cd_thresh = 0;
    a->info0a.c1664 = 0; a->v34.from_v90 = 0; a->peer0a = 0;
    /* V.92 9.1: Phase 1 is that of V.90, and V.8 cannot say V.92 (the NOTE
     * there; Table 5/V.8 has one bit for "V.90 or V.92 digital modem"), so
     * nothing above depends on ANS_MODE_V92. Phase 2 says it. */
    a->v92_both = 0; a->v92_data = 0; a->rd_gone = 0;
    memset(&a->ev, 0, sizeof a->ev);
    a->pcm_up = local.has_pcm && (cfg->modes & ANS_MODE_V92) != 0;
    /* V.92 Quick Connect is part of V.92 (a QC1a taken: 9.2.4.1);
     * ANS_MODE_NO_QC answers it as 0.7.3 did; a K56flex agreement takes
     * it away (modem/ans_k56.c) */
    v8ans_offer_qc(&a->v8, (cfg->modes & ANS_MODE_V90) && (cfg->modes & ANS_MODE_V92) && !(cfg->modes & ANS_MODE_NO_QC));
    a->x2_offered = 0;
    x2_offer(a);
    a->k56 = 0;
    k56_offer(a);
}

/* before the first sample: in ANS_V8BIS (only answer_init enters it) or in
 * ANS_V8 without K56flex on offer (V.8 after V.8bis has it on offer), with
 * the clock at 0 */
static int before_first_tick(const answer_t *a)
{
    return a->t == 0 && (a->phase == ANS_V8BIS || (a->phase == ANS_V8 && !a->k56_offered));
}

/* the offers depend on the law: settled before the first sample, and a
 * later call changes nothing */
void answer_x2_up31200(answer_t *a, int on)
{
    if (!before_first_tick(a)) return;
    a->x2_offered = (uint8_t)(on ? a->x2_offered | ANS_X2_UP31200 : a->x2_offered & ~ANS_X2_UP31200);
}

void answer_v90_cfg(answer_t *a, const p2d_cfg *cfg)
{
    if (!before_first_tick(a)) return;
    a->p2cfg = *cfg;
    /* as answer_init: this internal route gets no range check of its own */
    a->p2cfg.max_tx_code = cfg->max_tx_code >= 1 && cfg->max_tx_code <= 31 ? cfg->max_tx_code : V90_MAX_TX_CODE;
    x2_offer(a); k56_offer(a);
}

void ans_start_no_cm(answer_t *a)
{
    if (a->cfg.modes & V8_MOD_V22) ans_start_v22(a);
    else if (a->cfg.modes & V8_MOD_V21) ans_start_v21(a);
    else if (a->cfg.modes & ANS_V23_MODES) ans_start_v23(a, (a->cfg.v23_opts & ANS_V23_OPT_HALF) != 0, 0);  /* a bare V.23 terminal */
    else ans_fail(a, ANS_END_FAILED);
}

static int16_t tick_v8(answer_t *a, int16_t rx)
{
    int16_t tx = 0;
    /* V.32bis 6.1: a caller without V.8 answers the answer tone with a
     * steady 1800 Hz (only listened for during the tone: our own JM has
     * 1850 Hz in it) */
    if ((a->cfg.modes & V8_MOD_V32) && a->v8.state == V8A_ANSAM && v32_aadet_tick(&a->aadet, rx)) {
        ans_enter(a, ANS_V32_SIL); a->t = 0;
        return 0;
    }
    if (v8ans_tick(&a->v8, rx, &tx) != V8A_DONE) return tx;
    if (a->v8.result == V8A_RES_NO_CM) {           /* pre-V.8 caller */
        /* HST offered, and an endpoint linked now (decision 18): listen
         * for its back channel first; not after a QC1a was taken, which
         * decided HST (answer_hst_decided) and may have outlived the
         * endpoint */
        if ((a->cfg.modes & ANS_MODE_HST) && (a->cfg.modes & ANS_MODE_HST_LINKED)
            && !(a->v8.qc.flags & V8A_QC_ACCEPTED)) ans_start_hst_wait(a);
        else ans_start_no_cm(a);
        return tx;
    }
    a->used_v8 = 1;
    if (a->v8.result == V8A_RES_QC) {
        /* V.92 9.2.4.1: QCA1d at once; V.92 (V.90's PCM) is the choice. This
         * sample is ANSam's last: ANS_QC's scheme sends a->pcm */
        a->v8.selected = V8_SEL_V90;
        ans_start_qc(a);
        a->pcm = pcm_encode(a->p2cfg.alaw, tx);
        return tx;
    }
    if (a->v8.selected == V8_SEL_V90) ans_start_p2(a);     /* V.90 9.2.1.1.1 */
    else if (a->v8.selected == 1 && (a->cfg.modes & V8_MOD_V34)) ans_start_v34(a);
    else if (a->v8.selected == 3 && (a->cfg.modes & V8_MOD_V32)) ans_start_v32(a);
    else if (a->v8.selected == 4) ans_start_v22(a);
    else if (a->v8.selected == 10 && (a->cfg.modes & V8_MOD_V23)) ans_start_v23(a, 0, 0);
    else if (a->v8.selected == 11 && (a->cfg.modes & V8_MOD_V23HD)) ans_start_v23(a, 1, 0);
    else if (a->v8.selected == 12) ans_start_v21(a);
    else ans_fail(a, ANS_END_NO_COMMON);               /* nothing in common */
    return tx;
}

const ans_scheme_t ans_v8 = { tick_v8, NULL, NULL, NULL, NULL, NULL, NULL, 0 };

int16_t answer_tick(answer_t *a, int16_t rx)
{
    int16_t tx;
    ans_phase was = a->phase;
    int was_p2 = v34_phase2(a);
    int32_t budget;
    a->t = clk_sat_inc(a->t);
    tx = a->s->tick(a, rx);
    /* after Quick Connect's QTS: the data frame interval of the next sample
     * (8.3.6), for every Phase 3 of the call (modem/ans_v90.c) */
    if (a->v8.qc.flags & V8A_QC_GRID) a->v8.qc.grid = (uint8_t)(a->v8.qc.grid == 5 ? 0 : a->v8.qc.grid + 1);

    /* the backstop: its clock starts again with every phase (and with V.34's
     * Phase 2), not with the engines' own states */
    if (a->phase != was || (v34_phase2(a) && !was_p2)) a->t_phase = 0;
    else if (a->t_phase < INT32_MAX) a->t_phase++;
    budget = phase_budget(a);
    if (budget && a->t_phase > budget) {
        /* in a connected call, a retrain (its Phase 2 or Phases 3 and 4) that failed */
        ans_fail(a, ans_retrain_or(a, ANS_END_FAILED)); tx = 0;
    }
    return tx;
}

void answer_v90_line(answer_t *a, int echo_delay, int max_down, int max_up)
{
    a->echo_delay = echo_delay; a->max_down = max_down; a->max_up = max_up;
}

uint8_t answer_tick_lin(answer_t *a, int16_t rx)
{
    int alaw = a->p2cfg.alaw;
    int16_t tx = answer_tick(a, rx);
    if (a->s->pcm_out) return a->pcm;
    return pcm_encode(alaw, tx);
}

uint8_t answer_tick_pcm(answer_t *a, uint8_t rx)
{
    return answer_tick_lin(a, (int16_t)v90_octet_linear(a->p2cfg.alaw, rx));
}

int answer_snr_db10(const answer_t *a)
{
    const ans_scheme_t *m;
    int64_t num, den;
    int v;
    if (!a->connected) return -1;
    m = mod_scheme(a->modulation);
    if (!m || !m->snr_den || m->snr_den(a, &num, &den) != 0) return -1;
    v = probe_db10(num, den > 0 ? den : 1);
    return v < 0 ? 0 : v > 600 ? 600 : v;
}

int answer_rtd(const answer_t *a)
{
    const ans_scheme_t *m;
    int v;
    if (!a->connected) return -1;
    m = mod_scheme(a->modulation);
    if (!m || !m->rtd) return -1;
    /* 0: not measured (a retrain's Phase 2 that has not, or does not,
     * measure it): unknown, so that the status keeps the last measured
     * (0.8.0, E15: a call read 0 after a retrain where Phase 2 had
     * measured 3041 samples) */
    v = m->rtd(a);
    return v > 0 ? v : -1;
}

int answer_v34_echo(const answer_t *a, v34dx_echo_t *e)
{
    if (a->phase != ANS_V34 || (a->v34.state != V34A_DATA && a->v34.state != V34A_RENEG)) return -1;
    v34dx_echo(&a->v34.dx, e);
    return 0;
}

int answer_p34_echo(const answer_t *a, v34dx_echo_t *e)
{
    const p34d_t *p = &a->p34;
    if (a->phase != ANS_V90 || p->state >= P34_RETRAIN || (p->state != P34_DATA && !p->in_reneg)) return -1;
    e->in_db10 = e->res_db10 = -1;
    e->near_delay = p->ecd.delay;
    e->near_peak = ec_peak(&p->ec);
    e->near_loss_db10 = ec_loss_db10(&p->ec);
    e->far_delay = e->far_peak = e->far_loss_db10 = -1;
    return 0;
}

int answer_renegotiate(answer_t *a)
{
    switch (a->phase) {
    case ANS_V34: return v34ans_renegotiate(&a->v34, 0);
    case ANS_V90: return p34d_renegotiate(&a->p34);
    case ANS_V92: return v92d_renegotiate(&a->u.v92);
    case ANS_V32: return v32_renegotiate(&a->u.v32, V32_NRATES - 1);
    default: return -1;
    }
}

int answer_cleardown(answer_t *a) { return a->s->cleardown ? a->s->cleardown(a) : -1; }

int answer_retrain(answer_t *a) { return a->s->retrain ? a->s->retrain(a) : -1; }

int answer_moving(const answer_t *a)
{
    if (!a->connected || a->retraining) return 0;
    return a->s->moving ? a->s->moving(a) : 1;
}

int answer_end(const answer_t *a) { return a->phase == ANS_FAILED ? a->end : ANS_END_NONE; }

int answer_reneg_cev(const answer_t *a)
{
    switch (a->phase) {
    case ANS_V90:   /* the caller's S heard (P34_RENEG_S), else our Rd: rate_down's */
        return a->p34.state == P34_RENEG_S ? CEV_FAR : (a->p34.up_flags & P34_RN_FRAMES) ? CEV_FRAMES
             : (a->p34.up_flags2 & P34_RESYNC) ? CEV_OF(WHY_RX_ERRORS)
             : (a->p34.up_flags & P34_UP_LAST) ? CEV_OF(WHY_OURS) : CEV_OF(WHY_RX_ERRORS);
    case ANS_V92:   /* its Ru, our Rd asked for, or ours to drop the upstream */
        return a->u.v92.reneg_ours == 0 ? CEV_FAR : a->u.v92.reneg_ours == 2 ? CEV_OF(WHY_RX_ERRORS) : CEV_OF(WHY_OURS);
    case ANS_V34:   /* the caller's S heard (DX_RN_S), else ours: rate_down's */
        return v34dx_reneg_cev(&a->v34.dx);
    case ANS_X2: case ANS_K56:      /* only the client renegotiates */
        return CEV_FAR;
    case ANS_V32:   /* the caller's preamble heard, else ours (v32_t.rn_why) */
        return a->u.v32.rn_why == V32_WHY_FAR ? CEV_FAR : CEV_OF(a->u.v32.rn_why);
    default:
        return CEV_OF(WHY_OURS);
    }
}

/* the engine of the phase (V.90, V.92, x2, K56flex); between engines (a
 * retrain: its silence, its Phase 2; the end) the modulation's */
int answer_echo_delay(const answer_t *a) { return a->s->echo_delay ? a->s->echo_delay(a) : -1; }

int answer_odp_bypass(const answer_t *a)
{
    uint8_t f = a->v8.qc.flags;
    /* 9.2.5/V.92: after short Phase 1 (no CM, no JM), both P bits */
    if ((f & V8A_QC_ACCEPTED) && !(f & V8A_QC_FALLBACK)) return (f & V8A_QC_BYPASS) != 0;
    /* 9.3.1/V.92: V.92 at both ends (INFO0) and LAPM in the protocol category of CM and JM */
    return a->v92_both && a->v8.cm.has_prot && a->v8.cm.prot == V8_PROT_LAPM
           && a->v8.jm.has_prot && a->v8.jm.prot == V8_PROT_LAPM;
}

/* ANS_HST is ON, with the mailbox; connected, or ended, on any other path
 * is NONE; before that (ANS_HST_WAIT included), UNDECIDED (hst_link.h: a
 * linked endpoint holds T400 through any training) */
hst_link_t *answer_hst_link(answer_t *a, int *state)
{
    if (a->phase == ANS_HST) { *state = HST_LINK_ON; return &a->u.hst.link; }
    /* a V.22bis call that may become HST through the XID, until declined */
    if (a->phase == ANS_V22 && a->connected && ans_hst_xid(a) && !a->u.hst.link.xid_declined) {
        *state = HST_LINK_XID;
        return &a->u.hst.link;
    }
    *state = a->connected || a->phase == ANS_FAILED ? HST_LINK_NONE : HST_LINK_UNDECIDED;
    return NULL;
}

/* u.hst is not used by anything after an HST call (ANS_FAILED) */
unsigned answer_hst_reversals(const answer_t *a)
{
    return a->modulation == ANS_MOD_HST ? (unsigned)a->u.hst.reversals : 0u;
}

int answer_hst_decided(const answer_t *a)
{
    /* a QC1a taken decides it: no caller without V.8 (and V.8 after a
     * fall-back does not undo it) */
    if ((a->v8.qc.flags & V8A_QC_HEARD) && (a->v8.qc.flags & V8A_QC_ACCEPTED)) return 1;
    return a->phase != ANS_V8 && a->phase != ANS_V8BIS;
}

int answer_mp_snr_db10(const answer_t *a)
{
    int v = a->modulation == ANS_MOD_V90 ? (int)a->p34.snr_db10
          : a->modulation == ANS_MOD_V34 ? (int)a->v34.dx.snr_db10 : 0;
    return v <= 0 ? -1 : v > 600 ? 600 : v;
}
