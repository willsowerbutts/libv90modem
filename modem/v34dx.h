/* V.34 Phases 3 and 4, data mode, rate renegotiation and cleardown, full
 * duplex, for either role (V.34 11.3, 11.4, 11.6, 11.7); a retrain (11.5)
 * ends this module in DX_RETRAIN and its owner runs Phase 2 again.
 *
 *   answer modem: 70 ms of silence, S, S-bar, PP, TRN (our echo canceller
 *     trains: the caller is silent), J until the caller's S / S-bar; then
 *     silent while the caller's PP, TRN (equaliser training) and J come in;
 *     then S, S-bar, TRN, MP, MP', E, B1, data, while J, J', TRN, MP, MP',
 *     E, B1, data are received.
 *   call modem: silent while S, S-bar, PP, TRN, J come in; then S, S-bar,
 *     PP, TRN, J until the answerer's S / S-bar; then J', TRN, MP, MP', E,
 *     B1, data. (This is the part a V.90 digital modem takes when the caller
 *     selects V.34 in INFO1a, V.90 9.2.1.1.8, and it is the test peer.)
 *
 * One linear sample in, one out, at 8 kHz. Fixed-point, no allocation.
 * Transmitter: v34/ (bits to points) and v34mod; receiver: ec, v34up.
 *
 * The far receiver gets what it asks for: carrier, pre-emphasis and power
 * reduction (INFO1), 4 or 16-point TRN / MP / E (its J), trellis code,
 * non-linear encoder, shaping and precoder (its MP). What our own receiver
 * asks is in the cfg.ask_* fields; all zero is the plain choice (4-point,
 * 16 states, no non-linear encoder, minimum shaping, no precoding). */
#ifndef V90D_MODEM_V34DX_H
#define V90D_MODEM_V34DX_H
#include <stdint.h>
#include "seqhunt.h"
#include "ec.h"
#include "ecdly.h"
#include "tonedet.h"
#include "callev.h"
#include "supnote.h"
#include "v34up.h"
#include "v34mod.h"
#include "v34mp.h"
#include "../v34/v34.h"

typedef int  (*v34dx_getbit_fn)(void *user);
typedef void (*v34dx_putbit_fn)(void *user, int bit);

typedef struct {
    int answer;             /* 1 answer modem, 0 call modem */
    int sym_rate;           /* 2400, 3000 or 3200, both directions */
    int tx_car_num, tx_car_den;     /* our carrier (the far receiver's choice) */
    int rx_car_num, rx_car_den;     /* the far transmitter's carrier (our choice) */
    int tx_preemph;         /* pre-emphasis filter index the far receiver asked, 0..10 */
    int tx_pwr_red;         /* power reduction it asked, dB */
    int level;              /* nominal transmit power: RMS in sample units */
    int law;                /* 0: samples go to the line as they are; 1 mu-law, 2 A-law:
                               they pass a G.711 codec, so we send codec values only and
                               the echo canceller's reference is exact */
    int rtd;                /* round-trip delay from Phase 2, samples */
    int rtd_has_io;         /* ... which still contains our own path's delay (Phase 2 did
                               not know it either): taken off far_rtd once echo_delay is
                               found */
    int echo_delay;         /* our own sample path, as p34d_cfg: samples until the echo
                               starts to come back; -1 = find it during TRN */
    int md_len;             /* the far modem's MD, units of 35 ms */
    int lead;               /* answer: samples of silence before S */
    int peer_1664;          /* the far modem's INFO0 bit 25 (rates above 28800) */
    int max_rx_rate, max_tx_rate;   /* ceilings in bit/s, 0 = what the line gives */
    int symmetric;          /* 1: MP bit 50 = 0 */
    /* asked of the far transmitter */
    int ask_16pt;           /* J: 16-point TRN / MP / E */
    int ask_trellis;        /* MP bits 29:30 */
    int ask_nonlinear;      /* MP bit 31 */
    int ask_shaping;        /* MP bit 32 */
    int16_t ask_h[3][2];    /* precoder coefficients, 2.14; non-zero = MP Type 1 */
    int reneg_type0;        /* send the MP of a rate renegotiation as Type 0 (coefficients not repeated) */
    v34dx_getbit_fn getbit; /* data to send */
    v34dx_putbit_fn putbit; /* data received */
    void *user;
} v34dx_cfg;

typedef enum {
    DX_P3_SIL,      /* answer: silence before S */
    DX_P3_WAIT_S,   /* call: silent, waiting for S / S-bar */
    DX_P3_TX,       /* our S, S-bar, PP, TRN: echo canceller training */
    DX_P3_J,        /* our J, until the far S / S-bar */
    DX_P3_RX,       /* the far PP, TRN, J: equaliser training */
    DX_P4_TRN,      /* (S, S-bar or J') and TRN of Phase 4 or of a rate renegotiation */
    DX_P4_MP,       /* MP, MP' */
    DX_P4_E,        /* E, B1; waiting for both directions */
    DX_DATA,
    DX_RN_S,        /* S heard in data mode: waiting for its S-bar */
    DX_RETRAIN,     /* over: a retrain is due (the far modem's tone, or our own wish) */
    DX_FAILED
} v34dx_state;

enum {
    DX_OK = 0,
    DX_ERR_CFG,         /* symbol rate / carrier / filter that does not exist */
    DX_ERR_NO_S,        /* call: the first S never came */
    DX_ERR_RATE,        /* no data signalling rate in common, or parameters we cannot do */
    DX_ERR_B1,          /* B1 wrong */
    DX_ERR_CLEARDOWN,   /* the far modem cleared down (11.7) */
    DX_ERR_CARRIER,     /* signal lost in data mode */
    DX_ERR_HANGUP       /* we cleared down (v34dx_cleardown) */
};

/* v34dx_t.stop_note: the state (v34dx_state) in bits 0:7 */
#define DX_STOPPED     0x4000
#define DX_STOPPED_TX  0x0100       /* our transmitter was sending data (B1 out) */
#define DX_STOPPED_RX  0x0200       /* our receiver was delivering data (the far B1 passed) */
#define DX_NOTE_FAR    0x0400       /* the far end's S began the renegotiation under way */

/* Renegotiating back up (0.8.0, audit §6): after a rate drop of ours
 * (rate_down), once our receiver's error has been good for a higher rate
 * by Phase 4's own rule (v34up_rate_n: 4.5 dB above where the watch drops
 * it again, V34UP_SLACK_DB10) for V34DX_UP_SYMS (5 s), and our last renegotiation is at least
 * the grace old (V34DX_UP_GRACE_MS, doubled each time an up-step is
 * followed by a drop within it, at most 60 s), we renegotiate with the
 * higher ceiling: no higher than the rate the drop came from, nor the
 * configured cap. Only ever lowered inside a renegotiation the far end
 * began (reneg_limits): the raise is ours alone */
#define V34DX_UP_GRACE_MS 10000
#define DX_RESYNC_MS 2500           /* the error watch within this of data mode back from a resync: a drop;
                                       later, a renegotiation at the same ceilings first (a slip?) */
#define V34DX_UP_SYMS(sym_rate) (5 * (sym_rate))
#define DX_UP_DROPPED  0x01         /* up_flags: a drop of ours this call: up-steps may follow */
#define DX_UP_LAST     0x02         /* ... the last renegotiation of ours was an up-step */
#define DX_RN_FRAMES   0x04         /* the renegotiation of ours under way is for the frames: our
                                       receiver out of step with them (0.7.7's watch, V34UP_FRAMES;
                                       0.8.0: a renegotiation at the same ceilings, whose B1 brings
                                       the decoder back in step, where 0.7.7 retrained) */
#define DX_RS_ENTRY    0x02         /* up_flags2: data mode came back from a resync of ours (bits 2:3:
                                       the resyncs running, each soon after the last: DX_RS_RUN) */
#define DX_RS_RUN      3
#define DX_RS_GAP_MS   5000
#define DX_RS_BYP      0x30         /* up_flags2 bits 4:5: resyncs in a row that took a run judged
                                       a slip's (0.8.0 F19 review; rs_slip), each after
                                       one that relapsed (a resync left quiet for DX_RESYNC_MS
                                       starts the count afresh), DX_RS_RUN at most before the drop */
#define DX_HOLE_SLACK  32           /* rs_slip: a slip's run begins at the hole's start: up to this many
                                       symbols after it (the error rising as the fill ends), */
#define DX_HOLE_LEAD   64           /* ... or up to this many before (zpw sees the hole some 2 x 16
                                       symbols late: measured 28 to 36 in test_slips). A hole inside
                                       a run that was already going (a burst's) is no slip's */
#define DX_BYP_BURST   4            /* resyncs for slips where the rules drop: this many at once, */
#define DX_BYP_EVERY_MS 4000        /* ... one more back every this (15 a minute: slips every 5 s
                                       hold; a backstop under DX_RS_RUN; and the limit: a stream
                                       of slip-like runs this often is kept, rs_slip) */
#define DX_SLIP_HOST_MS 400         /* a run that follows a host's report and lasts this is a slip's (bursts of up to
                                       0.25 s with reports every 0.1 s brought a resync each;
                                       it waits for the run to outlast them) */
#define DX_HOST_BURST  2            /* resyncs a host's reports bring: this many at once, */
#define DX_HOST_EVERY_MS 5000       /* ... one more back every this */
#define DX_SLIP_ON     0x01         /* up_spare: the host's slip report waits for its confirmation
                                       (v34dx_slip, rs_tick: 0.8.0 follow-up) */
#define DX_SLIP_WAIT_MS 250         /* ... its run beginning within this of the slip's sample (the equaliser's
                                       delay, a host's count a little late), else it lapses */
#define DX_RESYNC      0x01         /* up_flags2: the renegotiation of ours under way is the error
                                       watch's first answer, at the same ceilings (a slip?); cause
                                       rx_errors, its time-out as a drop's */
#define DX_HOLD        0x08         /* nothing decoded goes to putbit (v34up_hold): from a renegotiation for the
                                       frames to its B1 (rx_begin_data clears it; up.rx_ready alone,
                                       without clearing B1's count, came back at once: 0.8.0 review I1) */

/* transmit signals, for tx_count[] / tx_first[] */
enum { DXS_SIL, DXS_S, DXS_SBAR, DXS_PP, DXS_TRN, DXS_J, DXS_JP, DXS_TRN4, DXS_MP, DXS_E, DXS_DATA, DXS_N };

#define DX_MAX_ECHO_DELAY 3839  /* the longest own-path delay that can be given */
#define DX_FBUF 256

typedef struct {
    v34dx_cfg   cfg;
    v34dx_state state;
    int         error;
    uint32_t    now, t;             /* sample clock; samples in this state (modem/clock.h) */
    int16_t     retrain_ours;       /* DX_RETRAIN: we asked for it, why (WHY_* of callev.h; 0 the far end's) */
    int16_t     stop_note;          /* for v90m_get_data_end: DX_NOTE_FAR while the renegotiation under
                                       way is the far end's; once the engine stops (DX_FAILED,
                                       DX_RETRAIN) also DX_STOPPED, the state it was in, and
                                       DX_STOPPED_TX / _RX if data moved again by then in that
                                       direction. (With retrain_ours, the int that was retrain_ours
                                       in 0.7.4: the size is 0.7's) */
    uint32_t    t_neg;              /* when Phase 4 or the rate renegotiation began */
    /* ---- transmit ---- */
    v34mod_t    mod;
    int         txsig; int32_t txn; /* signal and symbol index in it */
    int         tx_next;            /* leave J / TRN at the next chance; data at the end of its
                                       mapping frame (a renegotiation's or cleardown's S) */
    int         phase4;             /* S-bar is followed by TRN, not PP */
    int         tx_pts; int32_t tx_g;   /* TRN / MP / E: 4 or 16 points, and their gain */
    int32_t     trn_syms, trn4_syms;
    v34_tmod_t  tmod;
    v34_mp_t    mp;                 /* ours */
    int16_t     far_h[3][2];        /* precoding coefficients of the last Type 1 MP heard: zero until
                                       then, and a Type 0 MP leaves them alone (10.1.3.9) */
    uint8_t     mpbits[V34_MP_MAX_BITS]; int mplen;
    int         mp_sent, mpa_sent;
    v34_params_t tpar; v34_tx_t vtx; int32_t tx_dg;
    uint32_t    tx_count[DXS_N];    /* symbols sent of each signal so far */
    uint32_t    tx_first[DXS_N];    /* sample clock at the first / at the latest start */
    /* ---- echo ---- */
    ec_t        ec, fec;            /* near; far (round trip later), when far_on */
    int         ec_mu, far_on;
    ecdly_t     ecd;                /* what we sent; ecd.delay is our own path's delay in use */
    int32_t     trn_t;              /* samples of Phase 3 TRN sent */
    int32_t     pw_in, pw_res;      /* smoothed power into and out of the cancellers */
    int32_t     far_rtd;            /* the far echo's lag past the near one, samples: cfg.rtd,
                                       less our own path's delay when cfg.rtd_has_io (from
                                       Phase 3's TRN on). cfg.rtd stays whole: the time limits */
    int         far_back;           /* the far canceller's window starts this many samples
                                       before the near one's (during the far search: the near
                                       delay, kept while the search uses ecd.delay) */
    int         far_search;         /* Phase 2's round trip is past the near search's reach:
                                       Phase 3 also searches for the far echo near it */
    /* ---- receive ---- */
    sdet_t      sdet;
    v34up_t     up;                 /* the receiver; up.rx_ready: data */
    sres_t      sres;
    int         rxmode;
    int         md_done; int32_t md_wait;
    int         rx16;               /* 16-point decisions */
    /* sequences */
    uint16_t    jsr; int32_t jbits, j_at; int j_type;
    int         seq_j, seq_mp;
    int         got_j, got_jp, far_16pt; uint32_t t_jp;
    uint8_t     fbuf[DX_FBUF]; int fn; seqhunt_t sh;
    v34_mp_t    far_mp, cand; int cand_ok;
    int         got_far_mp, got_far_mpa, got_e, far_clear;
    int32_t     snr_db10;           /* receiver SNR when our MP was made, 0.1 dB */
    int         line_n;             /* what that allows, units of 2400 bit/s */
    /* data mode */
    int16_t     rates_done;
    uint8_t     up_grace;           /* renegotiating back up (0.8.0): s since our last renegotiation
                                       before an up-step, V34DX_UP_GRACE_MS doubled after each up-step
                                       a drop followed within it, to 60 s */
    uint8_t     up_flags;           /* DX_UP_*, and in bits 4:7 the receive rate a drop of ours came
                                       from (units of 2400 bit/s): up-steps go no higher. (rates_done,
                                       up_grace and up_flags: the int that was rates_done) */
    int         tx_rate, rx_rate;   /* bit/s */
    int16_t     tx_ready;
    uint16_t    t_rate;             /* when our receive ceiling last moved by our own hand (a drop,
                                       an up-step, a restore), in units of 8192 samples (1.024 s;
                                       wraps after 18.6 h): the grace runs from it, not from a
                                       renegotiation for the frames (0.8.0 review C1; with
                                       tx_ready: the int that was tx_ready) */
    int16_t     in_reneg;
    uint8_t     up_flags2;          /* DX_RESYNC (0.8.0 review C1; with in_reneg and up_spare, the int that
                                       was in_reneg) */
    uint8_t     up_spare;           /* DX_SLIP_ON (0.8.0 follow-up) */
    int16_t     clearing;
    int16_t     up_good;            /* symbols in a row with the line good for a higher rate (and
                                       clearing: the int that was clearing) */
    int         n_reneg;            /* rate renegotiations completed */
    int         tx_starts, rx_starts;   /* times data mode began in each direction: the first
                                       bit asked of getbit / given to putbit after each is
                                       the first bit of that stretch of data */
    /* the far modem's retrain tone, 10 ms blocks */
    tonedet_t   tone;               /* the far modem's retrain tone */
    int         rate_drops;
    uint32_t    slip_at;            /* the host's slip report (DX_SLIP_ON): from this sample of our clock */
    uint32_t    byp_at, host_at;    /* v34up_budget's clocks: DX_BYP_*, DX_HOST_* (0.8.0 follow-up) */
    uint8_t     byp_used, host_used;
    supnote_t   note;               /* the decision taken last (the supervisor's records) */
} v34dx_t;

/* Returns 0, or -1 (state DX_FAILED, DX_ERR_CFG). */
int     v34dx_init(v34dx_t *p, const v34dx_cfg *cfg);
int16_t v34dx_tick(v34dx_t *p, int16_t rx);
/* From data mode: rate renegotiation (11.6); max_rx_rate > 0 sets a new
 * ceiling for our receive direction first. Returns 0, or -1 when not in
 * data mode. */
int     v34dx_renegotiate(v34dx_t *p, int max_rx_rate);
/* From data mode: cleardown (11.7); ends in DX_FAILED / DX_ERR_HANGUP. */
int     v34dx_cleardown(v34dx_t *p);
/* From Phase 4 on: give up and ask for a retrain; the state goes to DX_RETRAIN. */
int     v34dx_retrain(v34dx_t *p);
/* The host says the stream slipped rel samples from now (rel < 0: before it;
 * v90m_line_slip): from data mode, the error watch's resync (the alarm's same-
 * rate renegotiation, under its rules) as soon as a run of bad symbols that
 * begins within DX_SLIP_WAIT_MS of it has lasted DX_SLIP_HOST_MS, where the
 * watch takes about a second (rs_tick; DX_HOST_* bound how many);
 * if no such run comes, nothing. Returns 0, or -1 when not in data mode. */
int     v34dx_slip(v34dx_t *p, int32_t rel);
/* who began the renegotiation now under way (CEV_* of callev.h): the far
 * end when its S was heard in data mode (DX_RN_S), else ours, rate_down's */
static inline int v34dx_reneg_cev(const v34dx_t *p)
{
    return p->state == DX_RN_S ? CEV_FAR : (p->up_flags & DX_RN_FRAMES) ? CEV_FRAMES
         : (p->up_flags2 & DX_RESYNC) ? CEV_OF(WHY_RX_ERRORS)
         : (p->up_flags & DX_UP_LAST) ? CEV_OF(WHY_OURS) : CEV_OF(WHY_RX_ERRORS);
}

/* Our transmit ceiling (bit/s, 0 = none) given the far receiver's own
 * projection for it at the symbol rate in use (INFO1 bits 30:33, x 2400
 * bit/s; 0 = none given): the lower of the two. V.34 11.4.1.1.3 takes the
 * lower of the two MPs; a caller whose MP asks for more than its own probe
 * projected (seen: INFO1c 28800, MP 31200) then gets the projection. */
static inline int v34_tx_ceiling(int max_tx_rate, int projected)
{
    int p = projected > 0 ? 2400 * projected : 0;
    if (p == 0 || (max_tx_rate > 0 && max_tx_rate < p)) return max_tx_rate;
    return p;
}

/* The echo cancellers now (internal: the library's own tests; not in the
 * public API). Delays are where a canceller's EC_NTAP window starts, samples
 * after we sent; a peak is ec_peak() within it. */
typedef struct {
    int in_db10, res_db10;      /* received power into them, and left after them:
                                   0.1 dB below 32767 squared */
    int near_delay, near_peak, near_loss_db10;  /* loss: of the echo path as modelled,
                                                   0.1 dB; -1 while the model is empty */
    int far_delay, far_peak, far_loss_db10;     /* all -1 when there is no far canceller */
} v34dx_echo_t;
void    v34dx_echo(const v34dx_t *p, v34dx_echo_t *e);

#endif
