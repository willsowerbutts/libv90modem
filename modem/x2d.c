/* x2 as its server, after the marker. See x2d.h.
 *
 * What the client sends, and when, is docs/history/x2-facts.md ("Phase 3
 * script", "Records", "Upstream"): RE of D-Modem
 * (https://github.com/D-Modem/D-Modem, docs/dsp/x2-details.md) and of
 * courier-emu (https://github.com/cryan209/courier-emu). Facts only; no code
 * of either. The receiver is p34d's (v34up). */
#include <string.h>
#ifdef X2D_TRACE
#include <stdio.h>
#define TR(...) fprintf(stderr, __VA_ARGS__)
#else
#define TR(...) ((void)0)
#endif
#include "x2d.h"
#include "clock.h"
#include "x2rec.h"
#include "v34mp.h"
#include "p2ans.h"
#include "pcmenc.h"
#include "callev.h"
#include "../v90/v90_pcm.h"
#ifdef P34D_TRACE
int16_t x2d_trace_tx(const x2d_t *d, int16_t y);    /* tools/trace.c: what the box really sent */
#endif

#define MS(ms) ((int32_t)(ms) * 8)
/* a silent octet of the line's law (mu-law 7f; A-law 55, 7f XOR 2A) */
#define SILENCE(d) ((uint8_t)((d)->cfg.alaw ? 0x55 : 0x7f))

#define TRN_KNOWN      512      /* symbols of the client's TRN used as a known reference (as p34d) */
#define MP_WORDS       4
#define MP_MD          5        /* the downstream signs (MP word 3's high byte) of every bank ("Banks") */
#define MP_BITS        X2REC_BITS(MP_WORDS)
#define E_ONES         20

/* our echo canceller trains on our TRN while the client is quiet: it stops
 * its J some 150 ms after our preamble began ("Phase 3 script") */
#define EC_QUIET_MS    150
#define EC_GUARD_MS    20
#define EC_FAST        3000     /* samples at full NLMS step (as p34d) */

/* time limits: each ends the call well within 10 s of the client's silence */
#define T_J_MS         6000     /* the marker to the client's J */
#define T_S4_MS        3000     /* our J words (X2TX_LEAD_N + PRE + TRN after its J) to its S */
#define T_MP_MS        6000     /* its S-bar to its MP: its TRN is some 1.6 s */
#define T_E_MS         6000     /* our first record to its E */
#define T_B1_MS        3000     /* its E to B1 received and our start segment sent */
#define T_RENEG_MS     6000     /* the client's S in data mode to data again */

enum { RX_WAIT_S, RX_KNOWN, RX_J, RX_SRES, RX_P4, RX_RN, RX_DATA, RX_IDLE };

/* where the call is, for the report (X2D_STAGE_*): a retrain from its start
 * to data mode again, or a rate change by what has come of it */
static int stage_now(const x2d_t *d)
{
    if (d->in_rt) return d->state == X2D_RT ? X2D_STAGE_RT : d->state == X2D_WAIT_J ? X2D_STAGE_RT3 : X2D_STAGE_RT4;
    if (d->state == X2D_DATA) return X2D_STAGE_DATA;
    if (d->state != X2D_RENEG) return X2D_STAGE_NONE;
    if (d->got_e) return X2D_STAGE_RENEG_B1;
    if (d->got_mp) return X2D_STAGE_RENEG_MP;
    return d->rxmode == RX_SRES ? X2D_STAGE_RENEG_S : X2D_STAGE_RENEG_TRAIN;
}

static void end(x2d_t *d, int err)
{
    TR("X2D %.3f end %d (state %d, rxmode %d)\n", d->now / 8000.0, err, (int)d->state, d->rxmode);
    d->stop_stage = err == X2D_ERR_RETRAINS ? d->rt_stage : stage_now(d);
    d->state = X2D_ENDED; d->error = err; d->t = 0;
    d->tx_ready = d->up.rx_ready = 0;
    d->rxmode = RX_IDLE;
}

static void enter(x2d_t *d, x2d_state s) { d->state = s; d->t = 0; }

int x2d_init(x2d_t *d, const x2d_cfg *cfg)
{
    int idx = (cfg->marker >> 4) & 7;
    memset(d, 0, sizeof *d);
    d->cfg = *cfg;
    if (d->cfg.echo_delay > X2D_MAX_ECHO_DELAY) d->cfg.echo_delay = X2D_MAX_ECHO_DELAY;
    x2tx_init(&d->tx);
    /* our record: the client may send N 12 (28800, F33C), as 0.7.x; N 13
     * (31200, F37C, the I-modem's) with cfg.up31200; less under the
     * host's upstream ceiling (spec X2) */
    {
        int up_n = d->cfg.up31200 ? 13 : 12;
        if (d->cfg.max_up_rate > 0 && d->cfg.max_up_rate / 2400 < up_n) up_n = d->cfg.max_up_rate / 2400;
        if (up_n < 1) up_n = 1;
        x2tx_record(&d->tx, x2rec_w0(15, up_n, 1, 1, 1, 1), X2TX_REC_W1);
    }
    ec_init(&d->ec); d->ec_mu = -1;
    ecdly_init(&d->ecd, d->cfg.echo_delay < 0 ? 0 : d->cfg.echo_delay);
    ecdly_near(&d->ecd, d->cfg.rtd);
    d->sym_rate = v34_symbol_rate(idx);
    v34_carrier(idx, cfg->marker & 1, &d->car_num, &d->car_den);
    d->rxmode = RX_WAIT_S;
    d->state = X2D_WAIT_J;
    if (d->sym_rate != 3000 && d->sym_rate != 3200) { end(d, X2D_ERR_CFG); return -1; }
    sdet_init(&d->sdet, d->sym_rate, d->car_num, d->car_den);
    d->sdet.div = 16;               /* nothing but S can be on the line */
    qamrx_init(&d->up.rx, d->sym_rate, d->car_num, d->car_den);
    v34_tdem_init(&d->up.tdem, V34_GPA, 4);
    tonedet_init(&d->tone_a, TONEDET_2400);
    return 0;
}

int x2d_down_rate(const x2d_t *d) { return d->state == X2D_DATA || d->state == X2D_RENEG ? d->down_rate : 0; }
int x2d_up_rate(const x2d_t *d) { return d->state == X2D_DATA || d->state == X2D_RENEG ? d->up_rate : 0; }

int x2d_cleardown(x2d_t *d)
{
    if (d->state == X2D_ENDED || (d->state != X2D_DATA && d->state != X2D_RENEG && !d->in_rt)) return -1;
    end(d, X2D_ERR_HANGUP);
    return 0;
}

/* ---- the client's MP ---- */

/* the client's upstream at rate (x2-facts.md "Upstream") */
static void up_cfg(const x2d_t *d, v34_cfg_t *c, int rate)
{
    memset(c, 0, sizeof *c);
    c->symbol_rate = (uint16_t)d->sym_rate; c->data_rate = (uint16_t)rate;
    c->trellis = V34_TRELLIS_64; c->expanded = 1; c->nonlinear = 1; c->scrambler = V34_GPA;
}

/* the highest rate of the client's upstream mask (word 1, bit n - 1 for
 * n x 2400 bit/s) that our record allows (its N: spec X2) and we can
 * receive. No second carrier tracker behind v34up's loop at 31200 (spec
 * X2's trap) */
static int pick_up_rate(x2d_t *d, uint16_t w1)
{
    int n;
    for (n = x2rec_w0_up_n(d->tx.rec_w0); n >= 1; n--) {
        v34_cfg_t c;
        if (!((w1 >> (n - 1)) & 1)) continue;
        if (d->cfg.max_up_rate && n * 2400 > d->cfg.max_up_rate) continue;
        up_cfg(d, &c, n * 2400);
        if (v34_params_init(&d->up.par, &c) == 0) return n * 2400;   /* (set again at E) */
    }
    return 0;
}

/* an MP that checks out; taken when the next one says the same (TRN's
 * decisions make a record now and then) */
static void on_mp(x2d_t *d, const uint16_t *w)
{
    int k, same = d->cand_ok;
    TR("X2D %.3f MP %04X %04X %04X %04X (state %d)\n", d->now / 8000.0, w[0], w[1], w[2], w[3], (int)d->state);
    for (k = 0; k < MP_WORDS; k++) {
        uint16_t a = (uint16_t)(k == 0 ? w[k] & 0x7fff : w[k]), b = (uint16_t)(k == 0 ? d->cand[k] & 0x7fff : d->cand[k]);
        if (a != b) same = 0;
        d->cand[k] = w[k];
    }
    d->cand_ok = 1;
    if (!same || d->got_mp) return;
    memcpy(d->mp, w, sizeof d->mp);
    d->index = x2_mp_rate(w[0]);
    d->pad_mode = x2_mp_pad(w[0]);
    /* the exact index asked for, and only one we have a bank for ("Rate
     * change": a client given another rate's levels hangs up), with the
     * banks' MD */
    if (d->index < 1 || !((X2D_RATE_MASK >> (d->index - 1)) & 1)) { end(d, X2D_ERR_RATE); return; }
    if (x2_mp_md(w[3]) != MP_MD) { end(d, X2D_ERR_RATE); return; }
    if (d->pad_mode > 2) { end(d, X2D_ERR_PAD); return; }
    d->up_rate = pick_up_rate(d, w[1]);
    if (!d->up_rate) { end(d, X2D_ERR_UP); return; }
    d->got_mp = 1;
    d->asked_index = d->index;
    /* above the host's ceiling: served all the same (a client given other
     * levels hangs up; word 1 is no cap: x2-facts.md), counted */
    if (d->cfg.max_down_rate > 0) {
        x2map_t m;
        x2map_init(&m, d->index, d->pad_mode, 0);
        if (x2map_bits(&m) * 8000 / X2MAP_N > d->cfg.max_down_rate) d->cap_ignored++;
    }
    x2tx_data(&d->tx, d->index, d->pad_mode, d->cfg.getbit, d->cfg.user);
    /* our record after the sync frames; in a rate change, our marker after
     * the data frame being sent ("Rate change": never before its MP) */
    x2tx_go(&d->tx);
}

/* ---- upstream data mode ---- */

static void put_data(void *user, int bit)
{
    x2d_t *d = (x2d_t *)user;
    /* from B1 on (as p34d), while our start segment may still be going down */
    if (d->up.rx_ready && d->cfg.putbit) d->cfg.putbit(d->cfg.user, bit);
}

/* E has just ended: B1 starts with the next symbol */
static void rx_begin_data(x2d_t *d)
{
    v34_cfg_t c;
    up_cfg(d, &c, d->up_rate);
    if (v34up_data_begin(&d->up, &c, put_data, d) != 0) { end(d, X2D_ERR_UP); return; }
    d->rxmode = RX_DATA;
    d->t_mark = d->now;
    sdet_init(&d->sdet, d->sym_rate, d->car_num, d->car_den);     /* watches for S from here on */
    tonedet_init(&d->tone_a, TONEDET_2400);
}

/* ---- descrambled bits ---- */

/* Phase 3: J (V.34's, either kind) twice in a row */
static void j_bit(x2d_t *d, int bit)
{
    int ty;
    d->jsr = (uint16_t)((d->jsr >> 1) | (bit << 15)); d->jbits++;
    ty = d->jsr == word16(v34_j4) ? 1 : d->jsr == word16(v34_j16) ? 2 : 0;
    if (!ty) return;
    if (ty == d->j_type && d->jbits - d->j_at == 16) {
        /* our training from the next octet; the client's Phase 4 begins with
         * S after a silence */
        x2tx_start(&d->tx);
        sres_init(&d->sres);
        d->rxmode = RX_SRES;
        d->t_mark = d->now;
        enter(d, X2D_TRAIN);
        return;
    }
    d->j_type = ty; d->j_at = d->jbits;
}

/* Phase 4: records (17 ones, a zero, ...) and E (20 ones) */
static void seq_bit(x2d_t *d, int bit)
{
    if (d->fn > 0) {
        d->fbuf[d->fn++] = (uint8_t)bit;
        if (d->fn == MP_BITS) {
            uint16_t w[MP_WORDS];
            if (x2rec_parse(d->fbuf, d->fn, w, MP_WORDS) == MP_WORDS) on_mp(d, w);
            d->fn = 0;
            if (d->state == X2D_ENDED) return;
        }
    }
    int sync = seqhunt_bit(&d->sh, bit);
    if (bit) {
        /* inside a record a zero breaks every run at 16 */
        if (d->sh.ones == E_ONES && d->got_mp && !d->got_e) {
            d->got_e = 1;
            TR("X2D %.3f E\n", d->now / 8000.0);
            rx_begin_data(d);
        }
        return;
    }
    if (sync) {
        memset(d->fbuf, 1, 17); d->fbuf[17] = 0; d->fn = 18;
    }
}

/* The client's S in data mode: its rate change ("Rate change"). Its S,
 * S-bar, TRN and MP as in its Phase 4; our answer after the MP (on_mp); its
 * E, and its V.34 data at the new upstream rate (rx_begin_data). The
 * carrier is locked: S is believed at once (as p34d). */
static void reneg_begin(x2d_t *d)
{
    /* the frames its V.34 decoder still holds from before S are data: they
     * go on now, but for a frame of margin (as p34d's s_heard). Called on
     * each sample from S heard on: an S too new in the decoder is waited
     * for (SDET_RUN_WAIT) */
    if (!v34up_s_flush(&d->up, &d->sdet)) return;
    /* its S before our data ever moved (our start segment going out): no
     * bit of the host's goes down until our answer's start segment is out
     * (ones in its place, should the start end before its MP is in) */
    if (d->state == X2D_START) x2tx_data(&d->tx, d->tx.index, d->tx.pad_mode, NULL, NULL);
    d->tx_ready = 0;
    d->got_mp = d->got_e = 0; d->cand_ok = 0;
    d->fn = d->sh.ones = 0;
    sres_resume(&d->sres);
    d->rxmode = RX_SRES;
    TR("X2D %.3f S in data mode\n", d->now / 8000.0);
    enter(d, X2D_RENEG);
}

/* ---- retrains (spec X1) ---- */

/* a retrain is due (ours: 1 we begin it; why: WHY_* of callev.h): the
 * exchange of x2rt, or the end past X2D_RT_MAX */
static void rt_begin(x2d_t *d, int ours, int why)
{
    d->rt_stage = stage_now(d);
    if (d->rt_far + d->rt_ours >= X2D_RT_MAX) { end(d, X2D_ERR_RETRAINS); return; }
    if (ours) d->rt_ours++; else d->rt_far++;
    d->rt_new = why + 1;
    d->in_rt = 1;
    TR("X2D %.3f retrain (%s, why %d)\n", d->now / 8000.0, ours ? "ours" : "the client's", why);
    d->tx_ready = 0; d->up.rx_ready = 0;
    d->rxmode = RX_IDLE;
    x2rt_init(&d->rt, (int16_t)d->cfg.level, d->cfg.rtd, ours);
    d->rt_oct = pcm_encode(d->cfg.alaw, 0);
    enter(d, X2D_RT);
}

/* the retrain's marker has come: Phase 3 and 4 afresh, as at the start-up
 * (a new receiver, transmitter and MP/E detector; the echo delay as
 * measured), at the symbol rate and carrier the marker names; the counts
 * and the report carry on */
static void rt_restart(x2d_t *d)
{
    x2d_cfg c = d->cfg;
    uint32_t now = d->now;
    int far = d->rt_far, ours = d->rt_ours, nw = d->rt_new, st = d->rt_stage, ai = d->asked_index, ci = d->cap_ignored;
    int up = d->up_rate;
    int m = x2rt_marker(&d->rt);
    /* the start-up's form of it: bit 0 the carrier, bits 1..3 PCM (6),
     * bits 4..6 the symbol rate index (0x69 -> 0x4d) */
    c.marker = (m & 1) | (6 << 1) | (((m >> 1) & 7) << 4);
    c.echo_delay = d->ecd.delay;
    TR("X2D %.3f retrain marker %02X: Phase 3 again\n", d->now / 8000.0, m);
    (void)x2d_init(d, &c);             /* (X2D_ERR_CFG ends it: not with 0x69) */
    d->now = now;
    d->rt_far = far; d->rt_ours = ours; d->rt_new = nw; d->rt_stage = st; d->asked_index = ai; d->cap_ignored = ci;
    d->up_rate = up;            /* (the last one, for v90m_x2.up_bps, until the new MP sets it) */
    d->in_rt = 1;
}

/* ---- one received symbol ---- */

static void rx_symbol(x2d_t *d)
{
    qamrx_t *r = &d->up.rx;
    int k;

    switch (d->rxmode) {
    case RX_KNOWN:
        if (v34up_known(&d->up, TRN_KNOWN)) {
            v34_tdem_init(&d->up.tdem, V34_GPA, 4);
            d->jsr = 0; d->jbits = d->j_at = 0; d->j_type = 0;
            d->rxmode = RX_J;
        }
        break;

    case RX_J: {
        /* 4-point decisions: TRN, then J */
        unsigned bits = v34up_dec4(&d->up, QRX_EQ | QRX_CARRIER | QRX_TIMING);
        for (k = 0; k < 2 && d->rxmode == RX_J; k++) j_bit(d, (int)((bits >> k) & 1));
        break;
    }

    case RX_SRES:
        if (!sres_symbol(&d->sres, r)) break;
        d->fn = d->sh.ones = 0;
        if (d->state == X2D_RENEG) {
            /* a rate change: its TRN, MP, MP' and E on 4 points (the
             * Courier's: x2-facts.md "Rate change") */
            v34_tdem_init(&d->up.tdem, V34_GPA, 4);
            TR("X2D %.3f S-bar ended (rate change)\n", d->now / 8000.0);
            d->rxmode = RX_RN;
            break;
        }
        /* TRN (4 points, then 16), the MP and E on 16 points (the J
         * words: our disassembly's "0343 must equal 09B0", courier-emu);
         * the descrambler finds its way within 23 bits */
        v34_tdem_init(&d->up.tdem, V34_GPA, 16);
        TR("X2D %.3f S-bar ended\n", d->now / 8000.0);
        d->rxmode = RX_P4;
        d->t_mark = d->now;
        break;

    case RX_RN: {
        /* 4-point decisions on what follows the client's S-bar in a rate
         * change. The equaliser stays as data mode left it (the signal's
         * scale is not data's); carrier and timing follow */
        unsigned bits = v34up_dec4(&d->up, QRX_CARRIER | QRX_TIMING);
        for (k = 0; k < 2 && d->rxmode == RX_RN; k++) seq_bit(d, (int)((bits >> k) & 1));
        break;
    }

    case RX_P4: {
        /* 16-point decisions. The 4-point part of TRN lands between them
         * (its points are the 16-point signal's power, not its inner ring):
         * the equaliser learns only from decisions close to a point; out of
         * lock (a packet bearer's slip during the client's MP to its E) the
         * carrier and timing loops pull in on the quadrants alone (k56d's gate,
         * 0.8.0) */
        unsigned bits = v34up_dec16(&d->up, V34UP_GATE_LOCK);
        for (k = 0; k < 4 && d->rxmode == RX_P4; k++) seq_bit(d, (int)((bits >> k) & 1));
        break;
    }

    case RX_DATA: {
        /* the upstream lost in data mode: our retrain with cfg.server_rt,
         * else the end (below) */
        int was_ready = d->up.rx_ready;
        int ev = v34up_data(&d->up, d->state == X2D_DATA, 0);
        if (ev == V34UP_B1_BAD || (!was_ready && d->up.rx_ready))
            TR("X2D %.3f B1 %d of %d bits wrong (mse %d, echo delay %d)\n", d->now / 8000.0, (int)d->up.vrx.b1_errors, (int)d->up.vrx.b1_bits, (int)d->up.rx.mse, d->ecd.delay);
        /* a rate change's B1 that cannot be decoded: the call was up, so
         * our retrain (as V.34's since 0.7.5); the start-up's ends it. Our
         * upstream lost: our retrain with cfg.server_rt, else the end. Out
         * of step with the client's frames (V34UP_FRAMES, 0.7.7's watch)
         * in data mode: our retrain, whatever cfg.server_rt says (0.8.0,
         * owner's decision D-E1: an upstream out of step stays garbled for
         * the rest of the call; spec X1's retrain, X2D_RT_MAX as for any) */
        if (ev == V34UP_B1_BAD) {
            supnote(&d->note, SUPR_X2_B1, d->state == X2D_RENEG ? SUPA_RETRAIN : SUPA_GIVE_UP, CEV_B1, 0);
            if (d->state == X2D_RENEG) rt_begin(d, 1, WHY_RX_ERRORS); else end(d, X2D_ERR_B1);
        } else if (ev == V34UP_FRAMES) {
            if (d->state == X2D_DATA) { supnote(&d->note, SUPR_X2_FRAMES, SUPA_RETRAIN, CEV_FRAMES, 0); rt_begin(d, 1, WHY_RX_FRAMES); }
        } else if (ev != V34UP_NONE) {
            int rt = d->cfg.server_rt && d->state == X2D_DATA;
            supnote(&d->note, SUPR_X2_LOST, rt ? SUPA_RETRAIN : SUPA_GIVE_UP, CEV_OF(WHY_RX_LOST), 0);
            if (rt) rt_begin(d, 1, WHY_RX_LOST); else end(d, X2D_ERR_CARRIER);
        }
        /* a deaf upstream (0.8.0, owner's decision D-F2): the error over
         * the rate's limit (what V.34's watch takes for a rate too high)
         * for X2D_DEAF_S seconds in a row of data mode is our retrain, at
         * most X2D_RT_MAX a call, then the end (X2D_ERR_RETRAINS). Before,
         * RMS 92 noise (some 23 dB) left the call up with 46 % of the
         * upstream bits wrong for as long as it lasted. x2 at its cleanest
         * point (27 dB) is over the limit three quarters of the time, for
         * at most a quarter of a second in a row (test_answer_x2, case 8) */
        if (d->state == X2D_DATA && d->up.rx_ready && d->up.rx.mse > d->up.mse_limit) {
            if (++d->deaf > X2D_DEAF_S * d->sym_rate) {
                d->deaf = 0;
                supnote(&d->note, SUPR_X2_DEAF, SUPA_RETRAIN, CEV_OF(WHY_RX_ERRORS), 0);
                rt_begin(d, 1, WHY_RX_ERRORS);
            }
        } else {
            d->deaf = 0;
        }
        break;
    }

    default:    /* RX_IDLE: keep the grid running, change nothing */
        qamrx_update(r, r->zr, r->zi, 0, 12);
        break;
    }
}

/* the echo canceller on our TRN: the client is quiet from some 150 ms into
 * our preamble; first the delay (when not known), then the canceller */
static void ec_schedule(x2d_t *d, int16_t rxs)
{
    int32_t from = MS(EC_QUIET_MS) + d->cfg.rtd + MS(EC_GUARD_MS);
    d->ec_mu = v34up_ec_schedule(&d->ec, &d->ecd, d->cfg.echo_delay < 0, 1, rxs, d->tx.n, &from, EC_FAST, 0);
}

/* the waits of the client's Phase 4 */
static int p4_late(const x2d_t *d)
{
    if (d->rxmode == RX_SRES)
        return clk_diff(d->now, d->t_mark) > X2TX_LEAD_N + X2TX_PRE_N + X2TX_TRN_N + MS(T_S4_MS) + 2 * d->cfg.rtd;
    return !d->got_mp && clk_diff(d->now, d->t_mark) > MS(T_MP_MS);
}

uint8_t x2d_tick(x2d_t *d, int16_t rxs)
{
    uint8_t octet;
    int16_t x;

    d->now++; d->t++;
    if (d->state == X2D_ENDED) return SILENCE(d);
    /* A-law (spec X4): the script's octets XOR 0x2A; the exchange's are
     * A-law already */
    octet = d->state == X2D_RT ? d->rt_oct : d->cfg.alaw ? (uint8_t)(x2tx_tick(&d->tx) ^ 0x2A) : x2tx_tick(&d->tx);
    /* the echo of this octet begins ecd.delay samples from now */
#ifdef P34D_TRACE
    ecdly_put(&d->ecd, x2d_trace_tx(d, (int16_t)v90_octet_linear(d->cfg.alaw, octet)));
#else
    ecdly_put(&d->ecd, (int16_t)v90_octet_linear(d->cfg.alaw, octet));
#endif
    x = ec_tick(&d->ec, ecdly_ref(&d->ecd, 0), rxs, d->ec_mu);
    ecdly_next(&d->ecd);

    /* receiver */
    if (d->state == X2D_RT) {
        /* the retrain's exchange, a sample behind (its octet goes next) */
        d->rt_oct = pcm_encode(d->cfg.alaw, x2rt_tick(&d->rt, x));
        if (d->rt.state == X2RT_DONE) rt_restart(d);
        else if (d->rt.state == X2RT_FAILED) end(d, X2D_ERR_RETRAIN);
        return octet;
    }
    if (d->rxmode == RX_WAIT_S) {
        (void)qamrx_tick(&d->up.rx, x);         /* input level for the AGC */
        if (sdet_tick(&d->sdet, x)) {
            v34up_sync_pp(&d->up, &d->sdet, d->sym_rate);
            v34trn_init(&d->up.ref, V34T_GPA);
            d->rxmode = RX_KNOWN;
        }
    } else {
        if (v34up_tick(&d->up, x, d->rxmode == RX_DATA)) rx_symbol(d);
        if (d->state == X2D_ENDED) return SILENCE(d);
        if (d->rxmode == RX_DATA && (d->state == X2D_DATA || d->state == X2D_START || d->state == X2D_RENEG)) {
            /* the client's S in data mode: its rate change (facts "Rate
             * change"); from our start segment on (its B1; its E is a record
             * before it), ours not yet out too (else its S would be decoded
             * as data until heard: Task 10d) */
            (void)sdet_tick(&d->sdet, x);
            if (d->sdet.present >= SDET_PRESENT) reneg_begin(d);
        }
        /* its Tone A from data mode on: its retrain (spec X1) */
        if ((d->state == X2D_DATA || d->state == X2D_RENEG) && tonedet_tick(&d->tone_a, x)) {
            rt_begin(d, 0, WHY_FAR);
            return d->state == X2D_ENDED ? SILENCE(d) : octet;
        }
        if (d->state == X2D_ENDED || d->state == X2D_RT) return d->state == X2D_ENDED ? SILENCE(d) : octet;
    }

    switch (d->state) {
    case X2D_WAIT_J:
        if (d->t > MS(T_J_MS)) end(d, X2D_ERR_NO_J);
        break;
    case X2D_TRAIN:
        if (d->tx.seg == X2TX_TRN) ec_schedule(d, rxs);
        else if (d->tx.seg > X2TX_TRN) d->ec_mu = -1;
        if (p4_late(d)) end(d, d->rxmode == RX_SRES ? X2D_ERR_NO_S4 : X2D_ERR_NO_MP);
        else if (d->tx.seg >= X2TX_SYNC) enter(d, X2D_MP);
        break;
    case X2D_MP:
        if (p4_late(d)) end(d, d->rxmode == RX_SRES ? X2D_ERR_NO_S4 : X2D_ERR_NO_MP);
        else if (d->tx.seg == X2TX_REC) { d->t_mark = d->now; enter(d, X2D_REC); }
        break;
    case X2D_REC:
        if (d->got_e && !d->e_sent) { x2tx_go(&d->tx); d->e_sent = 1; }   /* the start after this record */
        if (d->tx.seg == X2TX_START) enter(d, X2D_START);
        else if (!d->got_e && clk_diff(d->now, d->t_mark) > MS(T_E_MS)) end(d, X2D_ERR_NO_E);
        break;
    case X2D_START:
        /* data moves from our start's last frame: the owner hears of it
         * (V90M_EV_DATA_MOVING) before the first bit of data is taken */
        if (x2tx_data_next(&d->tx)) d->tx_ready = 1;
        if (d->tx_ready && d->up.rx_ready) {
            d->down_rate = x2tx_rate(&d->tx);
            d->in_rt = 0;
            enter(d, X2D_DATA);
        } else if (clk_diff(d->now, d->t_mark) > MS(T_B1_MS)) {
            end(d, X2D_ERR_B1);
        }
        break;
    case X2D_RENEG:
        /* our answer is out once x2tx is back in data with no change pending */
        if (d->got_mp && x2tx_data_next(&d->tx)) d->tx_ready = 1;
        if (d->tx_ready && d->up.rx_ready) {
            d->down_rate = x2tx_rate(&d->tx);
            enter(d, X2D_DATA);
        } else if (d->t > MS(T_RENEG_MS)) {
            end(d, X2D_ERR_RENEG);
        }
        break;
    default:
        break;
    }
    return octet;
}
