/* V.90 Phases 3 and 4 and data mode, digital modem side (V.90 9.3.1, 9.4.1).
 *
 *   silent: S, S-bar, PP, TRN, Ja from the caller (equaliser training, DIL
 *   descriptor) -> Sd, Sd-bar, TRN1d (the caller trains; we learn our echo),
 *   Jd until S is heard, Jd', the DIL until the second S / S-bar -> Ri until
 *   CPt, Ri-bar, TRN2d, MP until CP, MP' until CP' or E, Ed, B1d, data.
 *
 * One received linear sample in, one PCM octet out, at 8 kHz. The transmit
 * side is v90/ (integer logic), the upstream receiver is v34up (qamrx + v34/).
 *
 * What we impose on the caller's transmitter: 4-point CP / E / SCR (Jd bit
 * 47 = 0), 16-state trellis code, no non-linear encoder, minimum shaping, no
 * precoding (MP type 0).
 *
 * In data mode: rate renegotiation (9.6) started by either side, and
 * cleardown (9.7) by either side. A retrain (9.5) ends this module in
 * P34_RETRAIN, silent: the owner sends the 70 ms of silence, runs Phase 2
 * again (p2d_init_retrain) and then a fresh p34d. */
#ifndef V90D_MODEM_P34D_H
#define V90D_MODEM_P34D_H
#include <stdint.h>
#include "seqhunt.h"
#include "ec.h"
#include "ecdly.h"
#include "tonedet.h"
#include "callev.h"
#include "supnote.h"
#include "v34up.h"
#include "../v90/v90_tx.h"
#include "../v34/v34.h"

typedef int  (*p34d_getbit_fn)(void *user);
typedef void (*p34d_putbit_fn)(void *user, int bit);

typedef struct {
    int alaw;               /* law of our codec */
    int sym_rate;           /* upstream symbol rate from INFO1a: 3000, 3200 or 3429 (0.9.0;
                               24000 / 7, v34sr.h) */
    int car_num, car_den;   /* its carrier as a ratio of the symbol rate */
    int uinfo;              /* INFO1a bits 25:31 */
    int md_len;             /* INFO1a bits 18:24, units of 35 ms */
    int rtd;                /* round-trip delay from Phase 2, samples */
    int echo_delay;         /* samples from handing an octet to the line until its echo
                               starts to come back (driver buffering), 0..P34_MAX_ECHO_DELAY;
                               the canceller covers the 12 ms after that. -1 = not
                               known: measured during TRN1d (ecdly.h) */
    uint32_t down_rates;    /* Jd: downstream rates allowed, bit r = (r + 21) * 8000 / 6 bit/s; 0 = all */
    int max_up_rate;        /* upstream ceiling in bit/s; 0 = what the line gives */
    int down_rms;           /* the most our downstream data signal can have, linear RMS (what
                               INFO0d bits 33:37 told the caller); 0 = -9 dBm0, as v92d_cfg's.
                               The echo the upstream lives with in data mode follows from it */
    int rx_linear;          /* the received samples did not pass a G.711 encoder (a codec run in
                               linear mode): no quantiser in the start-up's noise model */
    p34d_getbit_fn getbit;  /* data to send */
    p34d_putbit_fn putbit;  /* data received */
    void *user;
} p34d_cfg;

typedef enum {
    P34_WAIT_S,     /* silent, waiting for S / S-bar */
    P34_MD,         /* waiting out the caller's MD */
    P34_TRAIN,      /* PP, TRN: equaliser training; then hunting the DIL descriptor in Ja */
    P34_SD,         /* Sd, Sd-bar, TRN1d: echo canceller training */
    P34_JD,         /* Jd until S */
    P34_DIL,        /* Jd', the DIL, until the S-bar that ends Phase 3 */
    P34_RI,         /* Ri until CPt */
    P34_TRN2D,      /* Ri-bar, TRN2d */
    P34_MP,         /* MP until CP */
    P34_MP_ACK,     /* MP' until CP' or E */
    P34_ED,         /* Ed, B1d; waiting for both directions */
    P34_DATA,
    P34_RENEG_S,    /* the caller's S heard in data mode: waiting for its S-bar */
    P34_RD,         /* Rd, Rd-bar, TRN2d of a rate renegotiation; then P34_MP as above */
    P34_SIL,        /* the caller asked for silence (CPs): Ed, silence until CP */
    P34_RT,         /* Rt, Rt-bar; then P34_MP */
    P34_RETRAIN,    /* over: a retrain is due (the caller's Tone A, or our own wish; also
                       Phase 4 not done 15 s plus 5 round trips after INFO1a, 9.4.1) */
    P34_FAILED
} p34d_state;

enum {
    P34_OK = 0,
    P34_ERR_NO_S,       /* the caller's first S never came */
    P34_ERR_JA,         /* no valid DIL descriptor */
    P34_ERR_UINFO,      /* UINFO outside what Sd can carry */
    P34_ERR_NO_S2,      /* no S after Jd (9.3.1.5) */
    P34_ERR_DIL_END,    /* the DIL was never ended */
    P34_ERR_CPT,        /* a CPt we cannot use */
    P34_ERR_CP,         /* a CP we cannot use */
    P34_ERR_RATE,       /* no common upstream rate */
    P34_ERR_B1,         /* the start-up's B1 wrong (no B1 in time: a retrain of ours, 9.4.1) */
    P34_ERR_CLEARDOWN,  /* the caller asked to clear down */
    P34_ERR_CARRIER,    /* upstream signal lost in data mode; or our renegotiation's Rd answered
                           by no S in 9.6.1's time: the caller gone, noise or a tone in its place */
    P34_ERR_HANGUP      /* we cleared down (p34d_cleardown) */
} ;

/* p34d_t.stop_note: the state (p34d_state) in bits 0:7 */
#define P34_STOPPED    0x4000
#define P34_STOPPED_TX 0x0100       /* our transmitter was sending data (B1d out) */
#define P34_STOPPED_RX 0x0200       /* our receiver was delivering data (the caller's B1 passed) */
#define P34_NOTE_FAR   0x0400       /* the caller's S began the renegotiation under way */

/* p34d_t.rd_unanswered (0.8.0): a renegotiation of ours whose Rd no S
 * answered by 9.6.1's time, our receiver still on the caller's data and
 * its signal there. A caller that missed our Rd (noise over its S) is still
 * there; one that hung up is not. So the first time we retrain
 * (P34_RD_RETRAIN, cause WHY_RX_LOST: the answerer takes a failure of that
 * retrain's Phase 2 for the caller gone, V90M_END_LOST). The answerer sets
 * P34_RD_SPENT in the engine of a later start-up of the same call: a
 * second Rd unanswered ends the call (P34_ERR_CARRIER), no second retrain.
 * Silence at that time (our signal watch counting) ends it at once */
#define P34_RD_RETRAIN 1
#define P34_RD_SPENT   2

/* Renegotiating the upstream back up (0.8.0, audit §6), as v34dx (its
 * V34DX_UP_*): after a drop of ours (rate_down), the receiver's error good
 * for a higher rate by TRN2d's own rule (v34up_rate_n) for P34_UP_SYMS
 * (5 s), and our last Rd at least the grace old, our Rd with that ceiling
 * (mp.max_rate), no higher than the rate the drop came from. reneg_limit
 * still only lowers it within a renegotiation the caller began */
#define P34_UP_GRACE_MS 10000
#define P34_RESYNC_MS 2500          /* as v34dx's DX_RESYNC_MS */
#define P34_UP_SYMS(sym_rate) (5 * (sym_rate))
#define P34_UP_DROPPED 0x01
#define P34_UP_LAST    0x02
#define P34_RN_FRAMES  0x04     /* our Rd under way is for the frames (0.7.7's watch): a renegotiation
                                   at the same ceiling, where 0.7.7 retrained (as v34dx's DX_RN_FRAMES) */
#define P34_RS_ENTRY   0x02     /* as v34dx's DX_RS_ENTRY (DX_RS_RUN, DX_RS_GAP_MS) */
#define P34_RS_RUN     3
#define P34_RS_GAP_MS  5000
#define P34_RS_BYP     0x30     /* up_flags2 bits 4:5: as v34dx's DX_RS_BYP */
#define P34_HOLE_SLACK 32       /* as v34dx's DX_HOLE_SLACK, DX_HOLE_LEAD, DX_BYP_*, DX_SLIP_*, DX_HOST_* */
#define P34_HOLE_LEAD  64
#define P34_BYP_BURST  4
#define P34_BYP_EVERY_MS 4000
#define P34_SLIP_HOST_MS 400
#define P34_HOST_BURST 2
#define P34_HOST_EVERY_MS 5000
#define P34_SLIP_WAIT_MS 250
#define P34_RESYNC     0x01     /* up_flags2: our Rd under way is the error watch's first answer,
                                   at the same ceiling (as v34dx's DX_RESYNC) */
#define P34_HOLD       0x08     /* nothing decoded goes to putbit (v34up_hold): from a renegotiation for the frames
                                   to its B1 (upstream_start clears it; 0.8.0 review I1, as v34dx's) */

#define P34_MAX_ECHO_DELAY 1919  /* the longest echo delay that can be given */
#define P34_FBUF 2720       /* longest sequence (DIL descriptor) plus a next frame sync */

typedef struct {
    p34d_cfg   cfg;
    p34d_state state;
    int        error;
    uint32_t   now, t;              /* sample clock; samples in this state (modem/clock.h) */
    uint32_t   t_mark;              /* when TRN1d began (Phase 3); from data mode on, when our Rd of
                                       the last rate renegotiation began (v90m_get_data_end) */
    int32_t    ja_at;               /* spec 4.3: the caller's Ja began at our input (its first
                                       symbol's centre, now's units, from our receiver's timing);
                                       -1 not yet */
    /* transmit */
    v90tx_t    tx;
    v90_jd_t   jd;
    v90_mp_t   mp;
    int32_t    sd_at;               /* spec 4.3: our first Sd octet left (now's units); -1 not yet */
    /* receive */
    ec_t       ec;
    int        ec_mu;
    int        sd_ph1;              /* spec 4.3: (sd_at - ja_at) mod 48, plus 1; 0 not known
                                       (v90m_diag.sd_phase48). (ja_at, sd_at and this sit in
                                       what were holes: p34d_t keeps its size, 0.8.0) */
    ecdly_t    ecd;                 /* what we sent, for the delayed echo reference; ecd.delay
                                       is the echo delay in use, given or measured */
    sdet_t     sdet;
    v34up_t    up;                  /* the receiver (up.ref: TRN reference); up.rx_ready: data */
    int        rxmode;
    int32_t    pp_q2;               /* spec 4.3: where PP(0)'s centre reached our input (now's
                                       units, Q2) as the receiver was synchronised: symbol n of
                                       Phase 3's upstream is n symbol periods later */
    sres_t     sres;
    int        s_events;            /* S / S-bar boundaries seen after Jd */
    /* sequence framing (Ja, CPt, CP) */
    uint8_t    fbuf[P34_FBUF];
    int        fn;                  /* bits collected, 0 = hunting for a frame sync */
    seqhunt_t  sh;                  /* run of ones */
    int16_t    want_cp;             /* 0: DIL descriptor, 1: CP sequences */
    int16_t    up_good;             /* renegotiating back up (0.8.0, as v34dx's): symbols in a row with the
                                       line good for a higher upstream rate (with want_cp: the int
                                       that was want_cp) */
    int        got_cpt, got_cp, got_cp_ack, got_e;
    int        got_cps, got_cps_ack;    /* CP with the request for silence (bit 30) */
    int32_t    snr_db10;            /* upstream slicer SNR when CPt arrived, 0.1 dB */
    v90_dil_t  dil;
    v90_cp_t   cp;                  /* scratch / last CP */
    uint16_t   peer_up_rates;       /* CP bits 36:48 */
    /* data mode */
    int        b1_left;             /* symbols of B1 still to come, <0 = not started */
    int16_t    tx_ready;
    uint8_t    up_grace;            /* ... s since our last Rd before an up-step (P34_UP_GRACE_MS, doubled
                                       after each up-step a drop followed within it, to 60 s) */
    uint8_t    up_flags;            /* P34_UP_*, and in bits 4:7 the upstream rate a drop of ours came
                                       from, units of 2400 bit/s (with tx_ready and up_grace: the
                                       int that was tx_ready) */
    int        down_rate, up_rate;  /* bit/s */
    int16_t    in_reneg;            /* a rate renegotiation is under way */
    uint16_t   t_rate;              /* when our upstream ceiling last moved by our own hand (a drop, an
                                       up-step, a restore), units of 8192 samples (as v34dx's; 0.8.0
                                       review C1; with in_reneg: the int that was in_reneg) */
    int16_t    clearing;            /* ... of ours, to send MP with drn = 0 */
    uint8_t    rd_unanswered;       /* P34_RD_*: our Rd that no S answered (0.8.0; with clearing
                                       and up_flags2, the int that was clearing: p34d_t keeps its
                                       size) */
    uint8_t    up_flags2;           /* P34_RESYNC (0.8.0 review C1; was rd_spare) */
    tonedet_t  tone_a;              /* Tone A (2400 Hz) watch */
    int16_t    retrain_ours;        /* P34_RETRAIN: we asked for it, why (WHY_* of callev.h; 0 the caller's) */
    int16_t    stop_note;           /* for v90m_get_data_end: P34_NOTE_FAR while the renegotiation under
                                       way is the caller's; once the engine stops (P34_FAILED,
                                       P34_RETRAIN) also P34_STOPPED, the state it was in, and
                                       P34_STOPPED_TX / _RX if data moved again by then in that
                                       direction. (With retrain_ours, the int that was retrain_ours
                                       in 0.7.4) */
    int        rate_drops;          /* renegotiations we began to lower the rate */
    /* TRN2d of the start-up (0.8.0 F20): the caller's signal (the canceller's
       output) and ours, their squares summed over trn2_n samples; and the
       upstream's SNR data mode is expected to give (p34d.c, data_snr), 0.1 dB,
       from which the start-up's rate was taken (0: not measured) */
    int64_t    trn2_cpw, trn2_tpw;
    int32_t    trn2_n;
    int32_t    snr_data_db10;
    uint32_t   slip_at;             /* the host's slip report waiting for its confirmation (slip_on): from
                                       this sample of our clock on (p34d_slip, 0.8.0 follow-up) */
    uint8_t    slip_on;
    uint8_t    byp_used, host_used; /* v34up_budget: P34_BYP_*, P34_HOST_* (0.8.0 follow-up) */
    uint32_t   byp_at, host_at;
    supnote_t  note;                /* the decision taken last (the supervisor's records) */
} p34d_t;

/* Returns 0, or -1 if the configuration cannot work (state is P34_FAILED). */
int     p34d_init(p34d_t *p, const p34d_cfg *cfg);
uint8_t p34d_tick(p34d_t *p, int16_t rx);
/* From data mode: start a rate renegotiation (9.6.1.1). The state leaves
 * P34_DATA and comes back to it when both directions carry data again; no
 * user bit is lost downstream. Returns 0, or -1 when not in data mode. */
int     p34d_renegotiate(p34d_t *p);
/* The host says the stream slipped rel samples from now (rel < 0: before): from
 * data mode, the error watch's resync as soon as a run of bad symbols that
 * follows it lasts P34_SLIP_HOST_MS (as v34dx_slip). Returns 0, or -1 when not in
 * data mode. */
int     p34d_slip(p34d_t *p, int32_t rel);
/* From data mode: clear down (9.7): a rate renegotiation whose MP carries
 * drn = 0, then silence. Ends in P34_FAILED with P34_ERR_HANGUP. Returns 0,
 * or -1 when not in data mode (the caller of this just stops then). */
int     p34d_cleardown(p34d_t *p);
/* From data mode or a rate renegotiation: retrain (9.5.1.1). The state goes
 * to P34_RETRAIN. Returns 0, or -1 when the call is not that far. */
int     p34d_retrain(p34d_t *p);

#endif
