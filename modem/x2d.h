/* x2 (U.S. Robotics, 1997) as its server, from the client's marker to data
 * mode (docs/history/x2-facts.md, "Phase 3 script", "Records", "Mapping",
 * "Upstream"). It plays the part for x2 that p34d plays for V.90: one
 * received linear sample in, one mu-law octet out, at 8 kHz.
 *
 *   silent: the client's S, S-bar, PP, TRN, J (V.34's, its symbol rate and
 *   carrier from the marker, scrambled with GPA): the equaliser trains ->
 *   our training script (x2tx) from the J on. The client is quiet a while
 *   after its J, and our echo canceller trains then, on our TRN -> the
 *   client's S, S-bar and TRN (4 points, then 16) at our J words; its MP, an
 *   x2 record of 4 words, on 16 points -> our record after the sync frames
 *   -> its MP' and E -> the start segment down, B1 up -> data both ways:
 *   x2map frames down, V.34 up (GPA, expanded shaping, 64 states, non-linear
 *   encoding), through v34up as in p34d.
 *
 * The client's MP decides: the downstream rate index it asks for (only an
 * index we have a bank for, X2D_RATE_MASK, which our record names, with
 * MD = 5 signs), the digital pad it measured (0, 3 or 6 dB), and the
 * upstream rates it can send (the highest our record allows is taken: N 12,
 * 28800, by default; N 13, 31200, with cfg.up31200; less under a host's
 * max_up_rate; spec X2).
 * Anything else ends the call: once the marker has come there is no way
 * back to V.34. So does a client that goes silent, at any point, within the
 * time limits below (all well under 10 s).
 *
 * The client's retrain (spec X1, x2-facts.md "Retrain"): its Tone A (2400
 * Hz, with its 1800 Hz guard tone) for more than 50 ms in data mode or in
 * its rate change (X2D_RT): the exchange of modem/x2rt (our 70 ms of
 * silence, Tone B, the reversals, our L1, its marker 0x69 on 2400 Hz), then
 * Phase 3 and 4 afresh as at the start-up (from X2D_WAIT_J: index 1, the
 * start-up's records and levels, a new receiver; the pad from its new MP).
 * Ours, the same exchange: a B1 of its rate change more than 1 in 8 wrong
 * (as V.34's since 0.7.5), with cfg.server_rt our upstream lost in data
 * mode, and a deaf upstream: in data mode the receiver's error over the
 * rate's limit (v34up's mse_limit) for X2D_DEAF_S seconds in a row (0.8.0,
 * owner's decision D-F2; before, such a call stayed up and deaf). At most
 * X2D_RT_MAX retrains a call, either side's; one more ends the call
 * (X2D_ERR_RETRAINS), and so does an exchange that fails
 * (X2D_ERR_RETRAIN: no reversal or marker in time, a marker other than
 * 0x69). The U.S. Robotics 56K, left unanswered, sends Tone A for some 17 s
 * and hangs up ("Unable to Retrain").
 *
 * A client's rate change in data mode (x2-facts.md "Rate change"; its S
 * is watched for from our start segment on, its B1's): its S
 * (X2D_RENEG; the data stops up, goes on down), S-bar, a short TRN and its
 * MP, on 4 points (not 16 as at the start-up), checked as at the start-up;
 * after the data frame being sent, our marker, our records in levels B, the start segment at the new rate
 * (x2tx); its E, B1 and data at its new upstream rate -> X2D_DATA. Never a
 * marker of ours before its MP.
 *
 * On an A-law line (cfg.alaw, spec X4) every octet the script sends is the
 * mu-law-domain octet XOR 0x2A; a retrain's exchange is true A-law.
 *
 * Fixed-point, no allocation. */
#ifndef V90D_MODEM_X2D_H
#define V90D_MODEM_X2D_H
#include <stdint.h>
#include "seqhunt.h"
#include "ec.h"
#include "ecdly.h"
#include "v34up.h"
#include "x2tx.h"
#include "tonedet.h"
#include "x2rt.h"
#include "supnote.h"

typedef int  (*x2d_getbit_fn)(void *user);
typedef void (*x2d_putbit_fn)(void *user, int bit);

/* the downstream rate indices we have level banks for, bit n - 1 for index
 * n: what our record says (word 1), and what the client's MP may ask for */
#ifndef X2D_RATE_MASK
#define X2D_RATE_MASK X2TX_REC_W1
#endif
#define X2D_MAX_ECHO_DELAY 1919     /* the longest echo delay that can be given (as p34d) */
#define X2D_FBUF 128                /* an MP (X2REC_BITS(4)) and then some */
#define X2D_RT_MAX 2                /* retrains a call, the client's and ours (spec X1) */
#define X2D_DEAF_S 5                /* seconds of a deaf upstream before our retrain (D-F2) */

typedef struct {
    int marker;             /* the client's 7 bits (p2ans x2_marker): bit 0 its carrier
                               (1 high), bits 4..6 its symbol rate index (3000 or 3200) */
    int rtd;                /* round-trip delay from Phase 2, samples */
    int echo_delay;         /* as p34d_cfg: samples until our echo starts to come back,
                               0..X2D_MAX_ECHO_DELAY; -1 = not known: measured while the
                               client is quiet during our TRN */
    int max_up_rate;        /* upstream ceiling in bit/s; 0 = what the client's MP allows (at
                               most our record's N: 28800, or 31200 with up31200) */
    int up31200;            /* 1: our record lets the client send N 13, 31200 (F37C, spec X2);
                               0: N 12, 28800 (F33C), the default */
    int max_down_rate;      /* the host's downstream ceiling in bit/s, 0 none: advisory, an
                               MP asking above it is served and counted (cap_ignored) */
    int level;              /* our Phase 2 level (a retrain's Tone B and L1), as p2ans_cfg */
    int alaw;               /* 1: an A-law line (spec X4): every octet of ours XOR 0x2A (the
                               mu-law-domain octet in A-law's level field), a retrain's
                               exchange in true A-law */
    int server_rt;          /* 1: our upstream lost in data mode starts our retrain
                               (V90M_OPT_X2_SERVER_RETRAIN); 0: it ends the call */
    x2d_getbit_fn getbit;   /* data to send */
    x2d_putbit_fn putbit;   /* data received */
    void *user;
} x2d_cfg;

typedef enum {
    X2D_WAIT_J,     /* silent: the client's Phase 3, to its J */
    X2D_TRAIN,      /* our script up to the sync frames; the client quiet, then its Phase 4 */
    X2D_MP,         /* sync frames until the client's MP has come */
    X2D_REC,        /* our record until the client's E */
    X2D_START,      /* the start segment down, B1 up */
    X2D_DATA,       /* data both ways */
    X2D_RENEG,      /* the client's S in data mode: its rate change, to data again */
    X2D_RT,         /* a retrain's exchange (x2rt); then X2D_WAIT_J afresh */
    X2D_ENDED       /* silent; error says why */
} x2d_state;

enum {
    X2D_OK = 0,
    X2D_ERR_CFG,        /* a marker with a symbol rate we do not receive */
    X2D_ERR_NO_J,       /* the client's Phase 3 (S ... J) did not come */
    X2D_ERR_NO_S4,      /* nor its Phase 4 */
    X2D_ERR_NO_MP,      /* nor its MP */
    X2D_ERR_RATE,       /* its MP asks for a rate index (or MD) we have no bank for */
    X2D_ERR_PAD,        /* ... or reports a pad we have no levels for */
    X2D_ERR_UP,         /* ... or no upstream rate we can receive */
    X2D_ERR_NO_E,       /* no E after our record */
    X2D_ERR_B1,         /* B1 not received in time, or wrong */
    X2D_ERR_CARRIER,    /* the upstream signal lost in data mode */
    X2D_ERR_RENEG,      /* a rate change of the client's not back in data mode in time */
    X2D_ERR_HANGUP,     /* we cleared down (x2d_cleardown) */
    X2D_ERR_RETRAIN,    /* a retrain's exchange failed (x2rt: no reversal or marker in
                           time, or a marker other than 0x69) */
    X2D_ERR_RETRAINS    /* one more retrain was due past X2D_RT_MAX (stage: rt_stage) */
};

/* where a retrain was due, or the call stopped (x2d_t.rt_stage, stop_stage;
 * v90m_data_end) */
enum { X2D_STAGE_NONE, X2D_STAGE_DATA, X2D_STAGE_RENEG_S, X2D_STAGE_RENEG_TRAIN, X2D_STAGE_RENEG_MP,
       X2D_STAGE_RENEG_B1,
       X2D_STAGE_RT, X2D_STAGE_RT3, X2D_STAGE_RT4 };     /* a retrain: its exchange (x2's Phase 2),
                                                          its Phase 3, its Phase 4 */

typedef struct {
    x2d_cfg    cfg;
    x2d_state  state;
    int        error;
    uint32_t   now, t;              /* sample clock; samples in this state (modem/clock.h) */
    uint32_t   t_mark;              /* a deadline's reference: when the current wait began */
    int        sym_rate, car_num, car_den;
    /* transmit */
    x2tx_t     tx;
    /* receive */
    ec_t       ec;
    int        ec_mu;
    ecdly_t    ecd;                 /* what we sent; ecd.delay the echo delay in use */
    sdet_t     sdet;
    v34up_t    up;                  /* the client's V.34: its Phase 3 and 4, its data */
    int        rxmode;
    sres_t     sres;
    /* J and records */
    uint16_t   jsr; int32_t jbits, j_at; int j_type;
    uint8_t    fbuf[X2D_FBUF]; int fn; seqhunt_t sh;
    uint16_t   mp[4], cand[4]; int cand_ok;
    int        got_mp, got_e, e_sent;
    int        index, pad_mode;     /* from the MP */
    int        tx_ready;
    int        down_rate, up_rate;  /* bit/s */
    tonedet_t  tone_a;              /* the client's Tone A (a retrain) in data mode and its rate change */
    /* retrains (spec X1; growth of 0.8.0 inside answer_t.u: the exchange's
     * DPSK, probe and state, the counts and the report) */
    x2rt_t     rt;
    uint8_t    rt_oct;              /* X2D_RT: the octet to send next */
    int        rt_far, rt_ours;     /* retrains begun, the client's and ours */
    int        rt_new;              /* one begun since the owner looked: WHY_* + 1 (callev.h), 0 none */
    int        in_rt;               /* from a retrain's start to data mode again */
    int32_t    deaf;                /* data-mode symbols in a row with the error over mse_limit */
    int        rt_stage;            /* X2D_STAGE_*: where the last retrain was due */
    int        stop_stage;          /* ... where the call stopped (X2D_ENDED), X2D_STAGE_NONE before */
    int        asked_index;         /* the latest MP's rate index taken, 0 none */
    int        cap_ignored;         /* MPs taken that asked above cfg.max_down_rate */
    supnote_t  note;                /* the decision taken last (the supervisor's records) */
} x2d_t;

/* Returns 0, or -1 (state X2D_ENDED, X2D_ERR_CFG) */
int      x2d_init(x2d_t *d, const x2d_cfg *cfg);
uint8_t  x2d_tick(x2d_t *d, int16_t rx);
/* bit/s in data mode (and in a rate change), else 0: down is ours */
int      x2d_down_rate(const x2d_t *d);
int      x2d_up_rate(const x2d_t *d);
/* From data mode, a rate change or a retrain: x2 has no cleardown signal of
 * its own; we go silent and the call ends (X2D_ENDED, X2D_ERR_HANGUP).
 * Returns 0, or -1 in a start-up's states and once ended. */
int      x2d_cleardown(x2d_t *d);

#endif
