/* V.32bis / V.32 duplex modem, 2400 symbols/s on an 1800 Hz carrier, echo
 * cancelled: 14400, 12000, 9600 and 7200 bit/s trellis coded, 4800 bit/s
 * uncoded. Written from Recommendation V.32bis (02/91). Answer mode (v32_init)
 * and call mode (v32_init_call). Fixed-point, sample-driven (8000 Hz, 16-bit
 * linear), no allocation: all state lives in the caller's v32_t. See
 * README.md. */
#ifndef V90D_V32_H
#define V90D_V32_H
#include <stdint.h>
#include "../modem/supnote.h"

/* data signalling rates: index 0..4, 2 + index bits per symbol */
#define V32_NRATES   5
#define V32_R4800    (1u << 0)
#define V32_R7200    (1u << 1)
#define V32_R9600    (1u << 2)
#define V32_R12000   (1u << 3)
#define V32_R14400   (1u << 4)
#define V32_RALL     0x1Fu
#define V32_BITRATE(idx) (2400 * (2 + (idx)))

/* v32_t.rt_why, who began the last retrain: the values of modem/callev.h's
 * WHY_* (api/v90modem.c checks that they are) */
#define V32_WHY_FAR       0     /* the far end: its 1800 Hz or AC */
#define V32_WHY_OURS      1     /* ours: v32_retrain, or a renegotiation step unanswered */
#define V32_WHY_RX_ERRORS 2     /* ours: the receiver's error */

typedef int  (*v32_getbit_fn)(void *user);
typedef void (*v32_putbit_fn)(void *user, int bit);

/* ---------------- coding (2.3, 4, 5.2, 5.3) ---------------- */
typedef struct { uint32_t reg; } v32_scr_t;
/* answer = 1: GPA (1 + x^-5 + x^-23), 0: GPC (1 + x^-18 + x^-23) */
int v32_scramble(v32_scr_t *s, int answer, int di);
int v32_descramble(v32_scr_t *s, int answer, int ds);

/* differential + trellis encoder state */
typedef struct { int y; int st; } v32_enc_t;      /* y = Y1<<1|Y2 of the last symbol; st = delay elements */
/* q = the symbol's data bits, Q1 (first in time) in the most significant
 * position; rate = index 0..4. Writes the signal point (scale of Figure 2-1)
 * and returns its label (Y0 Y1 Y2 Q3..; Y1 Y2 at 4800). */
int  v32_encode(v32_enc_t *e, int rate, int q, int *x, int *y);
/* the convolutional encoder alone (Figure 1): next state for state st
 * (a<<2 | b<<1 | c, c = Y0) and input y12 = Y1<<1|Y2 */
int  v32_trellis_next(int st, int y12);
/* the signal point for a label */
void v32_point(int rate, int label, int *x, int *y);
/* synchronising states: 0 = A, 1 = B, 2 = C, 3 = D (each +90 degrees) */
void v32_state_point(int abcd, int *x, int *y);

/* rate signal (Table 5): B0 is the most significant bit of the 16-bit word */
#define V32_RW_BASE  0x0991u      /* B4 B7 B8 B11 B15 */
#define V32_RW_SYNC  0xF111u      /* B0-B3 B7 B11 B15 */
#define V32_RW_E     0xF000u
uint16_t v32_rate_word(unsigned rates);          /* V32_R* mask -> 16-bit sequence */
unsigned v32_word_rates(uint16_t w);             /* and back */

/* ---------------- Viterbi decoder for the 8-state code ---------------- */
#define V32_VDEPTH 24
#define V32_UNIT   512            /* receiver units per signal space unit */
typedef struct {
    int      rate;
    int32_t  pm[8];
    uint16_t hist[32][8];         /* per step and state: label << 3 | previous state */
    int      pos; uint32_t n;
    uint8_t  next[8][4];
} v32_vit_t;
void v32_vit_init(v32_vit_t *v, int rate);
/* One received point (V32_UNIT per signal space unit). *hard = label of the
 * nearest point. Returns the label decided for the symbol V32_VDEPTH symbols
 * ago, or -1 while the decoder is still filling. */
int  v32_vit_step(v32_vit_t *v, int32_t zr, int32_t zi, int *hard);
/* Differential decoding of one decided label: returns the symbol's data bits
 * (Q1 in the most significant position); *yprev is the decoder's memory. */
int  v32_decode_bits(int rate, int label, int *yprev);

/* ---------------- transmitter ---------------- */
#define V32_TXL 12                /* pulse length, symbols */
#define V32_TXD 6                 /* symbols by which the line signal trails the canceller's reference */
/* the longest pulse v32tx_set_pulse takes: HST's forward pulse (modem/hst_tabs.h, HST_FL) */
#define V32_TXL_MAX 30
/* samples from the tick that generates a symbol to the centre of its pulse on the line */
#define V32_TX_DELAY ((V32_TXD + V32_TXL / 2) * 10 / 3)
typedef enum {
    V32_TX_SILENCE, V32_TX_AC, V32_TX_CA, V32_TX_AA, V32_TX_CC,
    V32_TX_S, V32_TX_SBAR, V32_TX_TRN, V32_TX_RATE, V32_TX_ONES, V32_TX_DATA,
    /* the synchronising state in `abcd`, which the caller sets before each
     * symbol (HST's training, modem/hst_fwd.c); V.32 never sends it */
    V32_TX_STATE
} v32_txmode;

typedef struct {
    int        answer;
    v32_txmode mode;
    /* symbols, carrier rotation applied, newest first. The line signal is
     * built from the ones V32_TXD back; the echo canceller's reference from
     * the newest, so that it leads the echo it has to model */
    int8_t     br[V32_TXL_MAX + V32_TXD], bi[V32_TXL_MAX + V32_TXD];
    const int16_t *pulse;         /* the line pulse: [10][pulse_len][2], v32_txh's layout */
    int        pulse_len;         /* symbols */
    int        acc;               /* pulse phase 0..9 (thirds of a sample) */
    int        newsym;            /* a symbol began with the sample just produced */
    int16_t    ref;               /* the echo canceller's reference for that sample */
    int        rot;               /* symbol count mod 4: carrier phase at the symbol */
    int32_t    gain;
    v32_scr_t  scr;
    v32_enc_t  enc;
    int        rate;              /* data rate index for ONES / DATA */
    uint16_t   rword; int rbit;   /* rate sequence being sent, next bit 0..15 */
    int        abcd;              /* last 4800 state sent */
    uint32_t   nsym;              /* symbols sent in this mode */
    v32_getbit_fn getbit; void *user;
} v32tx_t;

void    v32tx_init(v32tx_t *t, int answer, int level, v32_getbit_fn getbit, void *user);
/* A new symbol is generated by the next v32tx_tick() when this is true: the
 * mode set before that tick is the mode of that symbol. */
int     v32tx_symbol_due(const v32tx_t *t);
/* The line pulse (v32tx_init: V.32's own, V32_TXL symbols): `len` symbols,
 * 1 .. V32_TXL_MAX, of 10 phases a third of a sample apart, each `len`
 * complex taps (the carrier folded in, phase counted from the symbol's
 * start), Q14, in v32_txh's layout [phase][symbol age][re, im]. The gain set
 * by v32tx_init assumes V.32's line RMS per unit symbol gain. Set it before
 * the first symbol. With another pulse than V.32's no echo canceller's
 * reference is made (`ref` stays as it was, 0 from v32tx_init: HST's
 * forward channel has no canceller). An out-of-range `len` leaves the pulse
 * as it was. */
void    v32tx_set_pulse(v32tx_t *t, const int16_t *taps, int len);
void    v32tx_set_mode(v32tx_t *t, v32_txmode mode);
int16_t v32tx_tick(v32tx_t *t);

/* ---------------- echo canceller ---------------- */
#define V32_EC_NEAR 96            /* samples: near echo path, 12 ms */
#define V32_EC_FAR  96            /* samples: far echo window, 12 ms */
#define V32_EC_HIST 16384         /* transmit history: longest far echo delay, 2 s */
typedef struct {
    int16_t hist[V32_EC_HIST]; int hpos;
    int16_t xn[2 * V32_EC_NEAR]; int npos;     /* doubled delay lines, newest first */
    int16_t xf[2 * V32_EC_FAR];  int fpos;
    int32_t hn[V32_EC_NEAR], hf[V32_EC_FAR];   /* Q24 */
    int64_t energy;               /* sum of x^2 over both delay lines */
    int     bulk;                 /* far window starts this many samples back */
    int     near_delay;           /* and the near one this many (I/O buffering) */
    int64_t pw_in, pw_out;        /* smoothed power before / after cancelling, x256 */
} v32ec_t;
void    v32ec_init(v32ec_t *e);
/* far echo window from `samples` back (not less than V32_EC_NEAR: a far echo
 * nearer than that is the near canceller's) */
void    v32ec_set_bulk(v32ec_t *e, int samples);
/* before any tick: samples from handing a sample to the line until its echo
 * can start to come back (a driver's buffering); 0 when tx and rx are in step */
void    v32ec_set_near_delay(v32ec_t *e, int samples);
/* tx: the reference for the sample being sent (v32tx_t.ref, see v32_ec.c);
 * rx: the sample received; mu_shift: step 2^-mu_shift, negative = frozen.
 * Returns rx minus the echo estimate. */
int32_t v32ec_tick(v32ec_t *e, int16_t tx, int32_t rx, int mu_shift);

/* ---------------- receiver ---------------- */
#define V32_HELD_SYMS  96        /* data symbols a receiver can hold back (v32rx_hold) */
#define V32_RXP 48                /* fractional delays in the filter bank */
#define V32_RXN 33
#define V32_EQN 32                /* T/2-spaced equaliser taps */

typedef enum {
    V32_RX_TONE,                  /* detectors only (AA / CC tone, S) */
    V32_RX_S,                     /* S present: gain, timing; waiting for S-bar */
    V32_RX_TRAIN,                 /* S-bar and TRN against the known sequence */
    V32_RX_DD4,                   /* 4-point decisions: end of TRN, rate signals */
    V32_RX_DATA
} v32_rxmode;

typedef struct {
    int        answer;
    v32_rxmode mode;
    int16_t    ring[64]; int rpos;
    int32_t    tnext, t_integ;
    uint32_t   cph, dph;
    int        half;
    uint32_t   nsamp;             /* samples processed */
    /* band-edge timing */
    int32_t    lr, li, ur, ui;    /* resonators at 600 and 3000 Hz */
    int32_t    te;                /* last timing error (diagnostic) */
    /* raw T/2 history and detectors */
    int32_t    yr[8], yi[8]; int ypos;
    int64_t    pw_raw;            /* smoothed |y|^2 */
    int64_t    tone_p, tone_q;    /* smoothed Re(v v*[-4]) / 16 and |v|^2 / 16 */
    int        tone_run;          /* half symbols an 1800 Hz tone has been steady */
    int        pure_run;          /* ... and has been all there is on the line */
    int        rev_count; uint32_t rev_t; int rev_hold;   /* phase reversals seen, time of the last */
    int64_t    c4;                /* smoothed Re(y y*[-4]): S and S-bar */
    int64_t    sq;                /* smoothed power at 1800 Hz, for the same */
    int        s_run;             /* half symbols S has been present */
    /* gain, equaliser, carrier */
    int32_t    gain;              /* Q16 */
    int64_t    agc_acc; int agc_n;
    int32_t    xr[V32_EQN], xi[V32_EQN];
    int32_t    wr[V32_EQN], wi[V32_EQN];     /* Q24 */
    uint32_t   theta; int32_t freq;
    int32_t    o1r, o1i, o2r, o2i;           /* previous on-time samples (S-bar detector) */
    int        sbar_neg;
    int        s_lost;            /* calling modem, S mode: symbols with nothing on time in a row */
    uint32_t   nsym;              /* symbols in this mode */
    int32_t    mse;               /* smoothed |error|^2, 4096 = one signal space unit squared */
    int32_t    zr, zi;            /* last equalised point (diagnostic) */
    /* training reference and 4800 bit/s decoding */
    int        ref_idx;           /* reference symbol: < 0 S, 0..15 S-bar, then TRN */
    v32_scr_t  ref_scr;
    v32_scr_t  dscr_dir, dscr;    /* descramblers: TRN dibits taken directly; differential */
    int        abcd;              /* last 4800 state decided */
    uint32_t   trn_ones;          /* run of ONEs out of the direct descrambler */
    uint64_t   bits;              /* last 64 descrambled bits (differential path), newest in bit 0 */
    int        nbits;
    /* rate signals */
    uint16_t   rate_word;         /* last rate sequence accepted (0 = none) */
    int        rate_seen;         /* consecutive identical sequences */
    int        frame_bit;         /* bits since the last frame boundary, -1 = unsynchronised */
    uint16_t   e_word;            /* E sequence received (0 = not yet) */
    /* data */
    int        rate;
    v32_vit_t  vit;
    int        yprev;             /* differential decoder memory */
    uint32_t   ndata;             /* data symbols received */
    uint32_t   clamp;             /* decoded symbols still to discard (circuit 104 clamped) */
    /* data symbols held back (v32rx_hold) while what arrives may be a far
     * preamble: delivered (v32rx_release), or cut where it began (v32rx_cut) */
    int        hold;
    int        held_s;            /* symbols held, oldest first */
    uint32_t   held_t[V32_HELD_SYMS];   /* when each was decided (nsamp) */
    uint8_t    held_q[V32_HELD_SYMS];   /* its bits, descrambled, the first in the top bit of 2 + rate */
    v32_putbit_fn putbit; void *user;
    /* calling modem only (answer = 0): the answerer's AC / CA, 600 and 3000
     * Hz (6.1, 7.1). Its alternating part, half the difference of samples a
     * symbol apart, in which any 1800 Hz (our own AA / CC echo) cancels */
    int64_t    ac_p, ac_m;        /* smoothed power of it, and its product with itself a symbol back */
    int        ac_run;            /* half symbols AC has been there */
    int        ac_pure;           /* ... and has been all there is on the line */
    int        ac_rev; uint32_t ac_rev_t; int ac_hold;   /* AC <-> CA reversals seen, time of the last */
} v32rx_t;

/* samples from the pulse centre of the first reversed AC / CA symbol arriving
 * to ac_rev counting it (measured: test_acdet) */
#define V32_AC_LAT 20

void v32rx_init(v32rx_t *r, int answer, v32_putbit_fn putbit, void *user);
void v32rx_tick(v32rx_t *r, int32_t sample);
void v32rx_set_mode(v32rx_t *r, v32_rxmode mode);
/* received line level, RMS in 16-bit sample units */
int  v32rx_level(const v32rx_t *r);
/* data mode: from now on decided symbols are held, not delivered (a full
 * hold delivers its oldest symbol and goes on holding); release: the held ones
 * delivered, holding ends */
void v32rx_hold(v32rx_t *r);
void v32rx_release(v32rx_t *r);
/* the held symbols decided before t (nsamp) delivered, the rest dropped;
 * holding ends */
void v32rx_cut(v32rx_t *r, uint32_t t);
/* the held symbols dropped (a retrain); holding ends */
void v32rx_drop(v32rx_t *r);
/* samples from a data symbol's pulse centre at the receiver's input to the
 * moment its bits are decided, on a flat line: at 4800 the filter bank's
 * centre (16) and the equaliser's centre tap (16 T/2 taps, 26.67): 42.67;
 * at the trellis rates the Viterbi decoder's V32_VDEPTH less the one it
 * decides on, 23 symbols more (76.67): 119.33. test_caller's data straight
 * through renegotiations comes out with no bit lost or added over a window
 * of 3 samples at 4800 (42 .. 44) and 2 at the trellis rates (119 .. 120),
 * which agrees. A line that is not flat moves the equaliser's main tap
 * off its centre, and this with it (docs/limits.md) */
#define V32_RX_DLY     43
#define V32_RX_DLY_VIT 120

/* ---------------- the modem: start-up (6.1, 6.2), data, retrain (7) ---------------- */
typedef enum {
    V32S_AC1,        /* sending AC, waiting for the caller's 1800 Hz tone */
    V32S_CA,         /* sending CA, timing the round trip */
    V32S_AC2,        /* sending AC again until the caller's tone drops */
    V32S_SILENCE,    /* 16 symbols */
    V32S_S1, V32S_SBAR1, V32S_TRN1,   /* first receiver conditioning signal: echo canceller training */
    V32S_R1,         /* rate signal R1 until the caller's S arrives */
    V32S_WAIT,       /* silent for MT */
    V32S_RXTRAIN,    /* training on the caller's S, S-bar, TRN; waiting for R2 */
    V32S_S2, V32S_SBAR2, V32S_TRN2,   /* second receiver conditioning signal */
    V32S_R3,         /* rate signal R3 until the caller's E arrives */
    V32S_E,          /* our E */
    V32S_B1,         /* 128 symbols of scrambled ones */
    V32S_DATA,
    V32S_CLEAR,      /* R3 calling for a cleardown, then V32S_FAILED */
    V32S_FAILED,
    /* call mode (v32_init_call); data mode is V32S_DATA, the end V32S_FAILED */
    V32S_C_AA,       /* sending AA, waiting for AC and its first phase reversal */
    V32S_C_AA64,     /* reversal seen: AA for 64 T more */
    V32S_C_CC,       /* sending CC, timing the round trip (NT) until the second reversal */
    V32S_C_LISTEN,   /* silent: the answerer's S, S-bar, TRN train the receiver; R1 */
    V32S_C_SNT,      /* S for NT */
    V32S_C_S, V32S_C_SBAR, V32S_C_TRN,   /* receiver conditioning signal: echo canceller training */
    V32S_C_R2,       /* rate signal R2 until R3 (the receiver trains on the second S, S-bar, TRN) */
    V32S_C_E,        /* our E */
    V32S_C_B1,       /* scrambled ones until 128 T after the answerer's E */
    /* rate renegotiation (8), either mode (v32_rn.c), from data mode back to
     * V32S_DATA. Responding (8.2): HEARD, PRE1, PRE2, R5, E, B1; initiating
     * (8.1): PRE1, PRE2, R4, E, B1 */
    V32S_RN_HEARD,   /* the far preamble heard (104 clamped): waiting for its R4 */
    V32S_RN_PRE1,    /* our preamble: AA (call mode) or AC (answer mode), 56 T */
    V32S_RN_PRE2,    /* ... then CC or CA, 8 T */
    V32S_RN_R4,      /* ours: R4 until the far rate signal is read and R4 has gone on 64 T */
    V32S_RN_R5,      /* the far end's: R5 for 64 T */
    V32S_RN_E,       /* E (repeated for 64 T and a cleardown when there is no rate in common) */
    V32S_RN_B1,      /* scrambled ones at the new rate for 24 T */
    V32S_NSTATES
} v32_state;

#define V32_ERR_NONE     0
#define V32_ERR_NO_TONE  1     /* the caller's AA (the answerer's AC) never came, or never reversed */
#define V32_ERR_TRAIN    2     /* no S / no rate signal / no E in time */
#define V32_ERR_NO_RATE  3     /* nothing in common, or the far end asked for a cleardown */
#define V32_ERR_CARRIER  4     /* signal lost in data mode, or reception too poor for any rate */

/* ---------------- data mode's decisions: the policy hook ----------------
 * Every 10 ms of data mode (connected, no retrain or renegotiation under
 * way, cfg.no_auto_retrain 0) the modem hands its policy what it measures
 * and carries out the action the policy returns. Every decision to change
 * the rate, retrain or give up is the policy's; the modem keeps the
 * mechanics (8.1, 7) and the far end's requests (8.2, 7), which are
 * followed whatever the policy. v32_policy_default unless v32_set_policy
 * gave another (the link supervisor of issue #23, modem/sup.c, later). */
#define V32_PEV_NONE      0
#define V32_PEV_RENEG     1    /* a renegotiation ended, data moves again: ev_from the rate before, ev_far who began it */
#define V32_PEV_RETRAIN   2    /* data moves again after a retrain, either end's (ev_from the rate before) */
#define V32_PEV_RN_FAILED 3    /* data moves again after a retrain that a renegotiation of ours ended in
                                  (unanswered, never completed, or met by the far end's retrain;
                                  8 Note 3): ev_why its why, ev_from the rate before it */
#define V32_PEV_REFUSED   4    /* the last V32_ACT_RENEG could not be begun (no common rate below
                                  it, a V.32 peer, not in data mode): ev_why its why; nothing sent */
typedef struct {
    uint32_t ms;               /* data mode this call, ms (it stands still in retrains and renegotiations) */
    int      rate;             /* the rate in use (index) */
    unsigned rates;            /* the rates both ends are known to have: ours within the far end's
                                  own rate signal (calling: the answerer's R1; answering: the
                                  caller's R2), 4800 alone with a V.32 peer, the rate in use
                                  always. A drop to one of these cannot end in 8 Note 2's cleardown */
    unsigned rates_up;         /* the rates we may try for a raise: ours, calling within R1 (an
                                  answerer's R2 can hold back rates the caller has: the far R5 says) */
    int32_t  mse;              /* the receiver's error now (v32rx_t.mse, 4096 = one signal space unit squared) */
    int32_t  mse_avg;          /* the same followed over some 160 ms */
    int32_t  margin_db10;      /* 0.1 dB from mse up to where this rate is given up
                                  (v32_retrain_mse): below 0 the rate is failing */
    int      fit;              /* the highest of rates mse_avg allows (v32_rate_mse, as R3 is
                                  picked), else the lowest of rates */
    int      fit3;             /* the highest of rates_up that mse_avg allows with 3 dB to spare,
                                  else the lowest */
    int      can_reneg;        /* the far end may be asked (8.1): V.32bis, and no request of
                                  ours ended in a retrain since it last began one */
    int      ev, ev_from, ev_far, ev_why;   /* V32_PEV_* since the last call, once */
} v32_meas;

#define V32_ACT_NONE    0
#define V32_ACT_RENEG   1      /* renegotiate (8.1): R4 up to `rate` */
#define V32_ACT_RETRAIN 2      /* retrain (7.1, 7.2) */
#define V32_ACT_GIVE_UP 3      /* end the call (V32_ERR_CARRIER) */
typedef struct {
    int op;                    /* V32_ACT_* */
    int rate;                  /* V32_ACT_RENEG: the highest rate to ask for (index) */
    int why;                   /* V32_WHY_OURS or V32_WHY_RX_ERRORS: recorded as rn_why / rt_why */
} v32_act;
typedef v32_act (*v32_policy_fn)(void *ctx, const v32_meas *meas);

/* The default policy (v32_rn.c), its state in v32_t.pol:
 *  - the error over the rate's limit (margin_db10 < 0) for 2 s, counted
 *    leakily: renegotiate down to `fit`, a rate both ends have (one lower
 *    at least); with none lower, or no renegotiation possible, retrain. A
 *    renegotiation down that ends in a retrain counts as that retrain; a
 *    fourth such retrain with no minute of good reception between them
 *    gives up;
 *  - room for a higher rate with 3 dB to spare (fit3 > rate) for 10 s in a
 *    row, past the hold-off: renegotiate up to fit3. The hold-off is 1 min
 *    from the start of data mode and after any drop or retrain; a raise
 *    that the far end's R5 refused (8 Note 1), that ended in a retrain, or
 *    that is followed within 30 s by a drop or a retrain (either end's)
 *    doubles it, up to 16 min; a raise that holds 30 s halves it, to 1 min
 *    at least. */
#define V32POL_BAD_TICKS    200        /* 10 ms ticks: 2 s */
#define V32POL_UP_TICKS     1000       /* 10 s */
#define V32POL_FORGIVE      6000       /* a minute of good reception forgives one retrain */
#define V32POL_RT_MAX       3
#define V32POL_HOLD0_MS     60000u
#define V32POL_HOLD_MAX_MS  960000u
#define V32POL_JUDGE_MS     30000u
typedef struct {
    int32_t  bad;              /* ticks of poor reception, leaky */
    int32_t  up_run;           /* ticks in a row with room for a higher rate */
    int32_t  good;             /* ticks of good reception towards forgiving a retrain */
    int      auto_rt;          /* retrains of ours for poor reception, lately */
    uint32_t hold_ms;          /* the raise hold-off now */
    uint32_t hold_until;       /* no raise before this (v32_meas.ms) */
    uint32_t raised_at;        /* a raise of ours being judged: when it ended (0: none) */
    int      asked;            /* a raise of ours under way: the rate asked for (-1: none) */
} v32pol_t;
void    v32pol_init(v32pol_t *p);
v32_act v32_policy_default(void *ctx, const v32_meas *meas);

typedef struct {
    int           level;       /* transmit RMS, 16-bit sample units */
    unsigned      rates;       /* V32_R* enabled */
    v32_getbit_fn getbit;
    v32_putbit_fn putbit;
    void         *user;
    int           echo_delay;  /* samples of I/O buffering between our output and its echo's earliest return */
    int           no_auto_retrain;   /* 1: the policy is not asked: we never renegotiate or retrain
                                        for the line by ourselves (tests, measurements) */
} v32_cfg;

typedef struct {
    v32_cfg   cfg;
    int       call;            /* 1: call mode (v32_init_call) */
    int       retraining;      /* a retrain is running: connected stays 1, no data moves */
    v32tx_t   tx;
    v32ec_t   ec;
    v32rx_t   rx;
    v32_state state;
    int       error;
    uint32_t  nsamp;           /* samples since v32_init */
    uint32_t  seg;             /* transmit symbols in this state */
    uint32_t  t_state;         /* samples in this state */
    uint32_t  t_ca;            /* when the AC-CA reversal left (pulse centre) */
    uint32_t  t_ac2;           /* when the CA-AC reversal should leave / left */
    int32_t   mt;              /* round trip as measured, samples (includes the caller's 64T) */
    int       ca_len;          /* symbols of CA to send (0 = not known yet) */
    int64_t   tone_ref;        /* level of the caller's tone */
    int       drop_run;
    int       ec_mu;           /* echo canceller step now */
    int64_t   ec_best; uint32_t ec_block; int ec_stall;
    uint32_t  trn1_min;           /* TRN1: 1280 symbols plus the round trip (the far echo of TRN is back only then) */
    int32_t   erle_db10;       /* echo attenuation reached in training, 0.1 dB (diagnostic) */
    unsigned  r2_rates;        /* what the caller offered */
    int       rate;            /* rate index agreed (-1: none) */
    int       v32_only;        /* the far end's rate signal (R2 answering, R1 calling) had B4 or B8 clear */
    int       rx_e_seen;
    int       tx_ready, rx_ready;
    int       connected, bitrate;
    int       retrains;        /* retrains begun */
    int32_t   tone_data_run;   /* data mode: how long an 1800 Hz tone has been there */
    int       carrier;         /* data mode: line signal present */
    int32_t   lost_run;        /* data mode: samples without it */
    /* call mode */
    uint32_t  t_rev1;          /* the answerer's AC-CA reversal at our input (pulse centre) */
    uint32_t  t_cc;            /* our AA-CC transition leaving (pulse centre) */
    uint32_t  t_rev2;          /* the CA-AC reversal at our input */
    int32_t   nt;              /* round trip as measured, samples (includes the answerer's 64 T) */
    int32_t   snt_len;         /* symbols of S for NT */
    int64_t   pw_data;         /* data mode: received power (v32rx_t.pw_raw), slowly followed */
    uint16_t  r1_word, r2_word, r3_word;   /* rate signals received, sent, received */
    /* rate renegotiation (8), either mode, either role (v32_rn.c) */
    int       rn;              /* one is under way (data mode until the far E's 24 T are over) */
    int       rn_init;         /* 1: we began it (8.1), 0: the far end did (8.2) */
    int       rn_why;          /* V32_WHY_FAR, or why we began it (V32_WHY_OURS, V32_WHY_RX_ERRORS) */
    int       rn_heard;        /* the far preamble has been heard: the receiver reads rate signals */
    int       rn_from;         /* the rate before it */
    uint32_t  rn_t0;           /* where it began (nsamp) */
    int       renegotiations;  /* begun by the far end */
    int       reneg_ours;      /* begun by us */
    int       reneg_deaf;      /* one of ours ended in a retrain (unanswered, never completed, or met
                                  by the far end's retrain): the policy is told can_reneg 0 (8 Note 3)
                                  until the far end begins one; v32_renegotiate is not refused */
    int       rn_failed;       /* the retrain under way is one a renegotiation of ours ended in
                                  (V32_PEV_RN_FAILED to tell; its why in rn_why) */
    uint16_t  r4_word, r5_word;   /* the initiator's rate signal, the responder's (both ends
                                     initiating: the far end's R4 is r5_word) */
    int       rn_rate;         /* the highest rate common to R4 and R5 (-1: none) */
    int32_t   mse_data;        /* the receiver's error in data mode before the preamble came */
    /* data mode's decisions (v32_rn.c), every 10 ms of data mode */
    v32_policy_fn policy;      /* v32_set_policy's; NULL: v32_policy_default on pol */
    void     *policy_ctx;
    v32pol_t  pol;
    int       pol_div;         /* samples to the next 10 ms */
    uint32_t  data_ms;         /* data mode this call, ms (v32_meas.ms) */
    int32_t   mse_avg;         /* v32_meas.mse_avg (0: taken afresh at the next 10 ms) */
    int       pol_ev, pol_ev_from, pol_ev_far, pol_ev_why;   /* v32_meas.ev and the rest, still to be told */
    int       hold_quiet;      /* data mode: samples since the far preamble's tone (or AC) was last
                                  suspected, while the receiver holds its bits back */
    /* timing record for tests: symbols sent in each state the last time through */
    uint32_t  seg_len[V32S_NSTATES];
    int       rt_why;          /* the last retrain begun: V32_WHY_* below */
    supnote_t note;            /* the policy's last action (the supervisor's records) */
} v32_t;

/* answer mode (6.2): AC first */
void    v32_init(v32_t *m, const v32_cfg *cfg);
/* call mode (6.1): AA first. Annex A: the owner may hold the output back
 * (send silence instead) while AA is sent; nothing else depends on it. */
void    v32_init_call(v32_t *m, const v32_cfg *cfg);
int16_t v32_tick(v32_t *m, int16_t rx);
/* data mode: start a retrain (7.2 answering, 7.1 calling). Returns 0, or -1
 * when not in data mode. */
int     v32_retrain(v32_t *m);
/* data mode (connected, no retrain or renegotiation under way): begin a
 * rate renegotiation (8.1) asking for `rate` (index) and the enabled rates
 * below it. The far end's R5 may hold the result lower (8 Note 1); no far
 * preamble within 1 s and the round trip, or no end to the exchange within
 * 3 s and the round trip, is a retrain (rt_why V32_WHY_OURS), after which
 * the policy is told can_reneg 0 until the far end begins one (this call is
 * not refused for that). Returns 0, or -1 when not in data mode, one is
 * already under way, the peer is V.32 (B4 or B8 clear in its rate signal),
 * or no enabled rate is at or below `rate`. */
int     v32_renegotiate(v32_t *m, int rate);
/* The receiver's error mse (v32rx_t.mse's units) as an SNR at the rate in
 * force, 0.1 dB, 0..600; and as a margin, 0.1 dB from mse up to where that
 * rate is given up (v32_meas.margin_db10's measure). Rate in force only:
 * -1 / 0 before one is */
int     v32_snr_db10(const v32_t *m, int32_t mse);
int     v32_margin_db10(const v32_t *m, int32_t mse);
/* the policy asked every 10 ms of data mode (see v32_meas); NULL: the
 * default's again. Set at any time; the default's state stays in v32_t.pol */
void    v32_set_policy(v32_t *m, v32_policy_fn fn, void *ctx);

/* ---------------- AA detector for the V.25 / V.8 answer sequence ----------------
 * A V.32 / V.32bis caller answers the 2100 Hz tone with AA, a steady 1800 Hz
 * tone (6.1; Annex A.2.2). Feed every received sample while the answer tone
 * is being sent (and only then: our own V.21 JM has a tone at 1850 Hz);
 * v32_aadet_tick returns 1 once 1800 Hz has been there at -43 dBm0 or more,
 * and 12 dB over what there is at 2400 Hz, for 100 ms (the 64 symbol
 * intervals of 6.2 are 27 ms; an answer tone leaves time to be surer). */
#define V32_AADET_RUN 800
typedef struct {
    uint32_t ph, ph2;
    int32_t  i1, q1, i2, q2;      /* 1800 Hz */
    int32_t  j1, r1, j2, r2;      /* 2400 Hz */
    int64_t  pw, pw2;
    int      run;
} v32_aadet_t;
void v32_aadet_init(v32_aadet_t *d);
int  v32_aadet_tick(v32_aadet_t *d, int16_t rx);

#endif
