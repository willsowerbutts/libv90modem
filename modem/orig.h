/* Calling modem, from the moment the far end has answered (dialling, tones
 * and call progress are the owner's) to data mode:
 *
 *   V.8 (modem/v8orig: answer tone, CI, CM / JM / CJ) ->
 *     JM selects PCM (V.90)     -> the V.90 analogue modem (modem/v90a: Phase 2
 *                                  to data mode, cleardown; PCM downstream,
 *                                  V.34 upstream; with ORIG_MODE_V92 too, V.92
 *                                  with PCM upstream when the answerer offers
 *                                  it in Phase 2, V.90 otherwise)
 *     JM selects V.34           -> V.34 call modem (modem/v34orig: Phase 2,
 *                                  Phases 3 and 4, data, retrains, rate
 *                                  renegotiation, cleardown)
 *     JM selects V.32bis / V.32 -> V.32bis 6.1, calling modem (v32_init_call)
 *     JM selects V.22bis / V.22 -> V.22bis 6.3.1.1, calling modem (v22m)
 *     JM selects V.21           -> V.21 channel 1 out (980 / 1180 Hz),
 *                                  channel 2 in (1650 / 1850 Hz)
 *   the answer tone is ANS (a pre-V.8 answerer, V.25):
 *     V.32bis on offer: V.32bis Annex A, the calling automode modem (A.2.1):
 *       AA once ANS has been heard for 1 s, while it lasts and after it;
 *       AC with a phase reversal                  -> V.32bis 6.1
 *       the unscrambled binary 1 of V.22bis for 155 ms: AA stops; ANS
 *         had lasted more than 800 ms from the start of AA -> 456 ms of
 *         silence, then V.22bis 6.3.1.1 (A.2.1.3); otherwise its timer Tc
 *         of 3.1 s runs first, AC still welcome (A.2.1.2)
 *       neither, 1.5 s after the end of ANS, V.21 on offer: AA stops (its
 *         1800 Hz would mask channel 2), a steady channel 2 mark -> V.21;
 *         AC from then on is still answered with AA (A.2.1.1)
 *     otherwise:
 *       its unscrambled binary 1 at 2400 Hz -> V.22bis 6.3.1.1
 *       a steady mark on V.21 channel 2     -> V.21
 *     Bell on offer: the Bell answer tone (below) as well
 *
 * Bell 103 and Bell 212A (ORIG_MODE_BELL103 / ORIG_MODE_BELL212A, off unless
 * asked for): V.8 has no way to offer them, so they are what a caller does
 * when no V.8 comes about. The Bell answer tone is 2225 Hz within some 10 Hz
 * (modem/belltone); the order:
 *   1. ANSam, and a V.8 mode offered          -> V.8, as above (Bell is not
 *                                                 in CM; the answerer chooses)
 *   2. 2225 Hz before any 2100 Hz tone was told (a pre-V.8 Bell answerer),
 *      or after ANS (V.25) while waiting for a legacy answerer:
 *        212A offered                         -> Bell 212A
 *        otherwise                            -> Bell 103
 *   3. only Bell offered: ANSam or ANS is no tone to answer with CM (nor is CI
 *      sent before it); silent (ORIG_BELL) after it, listening:
 *        2225 Hz, 212A offered                -> Bell 212A
 *        2225 Hz, only 103                    -> Bell 103
 *        only 103: a carrier in the Bell 103 answer channel (2025..2250 Hz,
 *          not 2100 Hz) for 150 ms            -> Bell 103 (as the plain
 *          modems of the time: a V.22 answerer's unscrambled ones, 2250 Hz,
 *          are such a carrier)
 *        212A and 103: that carrier for 6 s without 2225 Hz -> Bell 103 (an
 *          answerer that offers 212A plays 2225 Hz after 4 s of it; the
 *          library's does)
 *   4. Bell 212A started and no 1200 bit/s answer within 3 s, 103 offered
 *                                             -> Bell 103
 * Bell 212A: V.22 at 1200 bit/s as the calling modem (the low channel, 1200 Hz
 * carrier, the V.22 scrambler), its scrambled ones from the moment the tone is
 * told (no unscrambled ones are heard, so V.22's 456 ms wait has nothing to
 * time from), data 765 ms after the answerer's scrambled ones (6.3.1.2.1 c);
 * no 2400 bit/s, no retrain. Bell 103: 300 bit/s FSK, mark 1270 / space 1070
 * Hz out, 2225 / 2025 Hz in, start-stop as V.21.
 *
 * V.23 (V8_MOD_V23, or V8_MOD_V23HD with ORIG_V23_OPT_HALF in v23_opts):
 * after V.8's V.23 (duplex or half duplex), or after ANS when V.23 is on
 * offer: the answerer's mark held 300 ms (1300 Hz; 390 Hz with
 * ORIG_V23_OPT_REV, where we send forward), or, half duplex, ANS gone 100
 * ms with nothing else on offer (else at LEGACY_MS, which would otherwise
 * end the call; then no turn of ours before the answerer is heard).
 * ORIG_V23 runs modem/v23 in e.v23: silent until the answerer's carrier
 * has held mark 450 ms, then ours; data 200 ms later. ORIG_END_NO_CARRIER
 * if that takes over 20 s, ORIG_END_LOST once the carrier has been gone
 * 400 ms in data mode; half duplex as modem/v23.h says.
 *
 * Data: a bit pump, as in modem/answer.h. V.21 carries start-stop characters
 * (handed on as start, 8 data, stop bits); V.22bis, V.32bis and V.34 a
 * synchronous stream. One sample in, one sample out, fixed point, no allocation. */
#ifndef V90D_MODEM_ORIG_H
#define V90D_MODEM_ORIG_H
#include "v8orig.h"
#include "v22bis.h"
#include "v21.h"
#include "v23.h"
#include "async.h"
#include "v34orig.h"
#include "v90a.h"
#include "x2c.h"
#include "k56c.h"
#include "v8bis.h"
#include "belltone.h"
#include "tonedet.h"
#include "../v32/v32.h"
#include "callev.h"

typedef enum {
    ORIG_V8,          /* V.8: waiting for the answer tone, CM / JM */
    ORIG_LEGACY,      /* ANS heard: waiting for V.32bis, V.22bis or V.21 from the answerer */
    ORIG_V22,         /* V.22bis / V.22, start-up and data */
    ORIG_V21,         /* V.21 */
    ORIG_FAILED,
    ORIG_V32,         /* V.32bis / V.32, start-up and data */
    ORIG_V34,         /* V.34, Phase 2 to data mode, its retrains included */
    ORIG_V90,         /* V.90 analogue modem, Phase 2 to data mode */
    ORIG_BELL,        /* only Bell offered, ANSam or ANS heard: silent, waiting for a Bell answerer */
    ORIG_V23,         /* V.23 (e.v23, modem/v23): by default the 75 bit/s backward channel
                         (390/450 Hz) out, the 1200 bit/s forward channel (1300/2100 Hz)
                         in; or the other way round, or half duplex */
    ORIG_X2,          /* the x2 client (modem/x2c), from the server's L1 on */
    ORIG_K56          /* the K56flex client (modem/k56c), from the server's flagged INFO1a on */
} orig_phase;

/* the modulation of a connection: the numbers of ANS_MOD_* (modem/answer.h) */
#define ORIG_MOD_NONE   0
#define ORIG_MOD_V21    1
#define ORIG_MOD_V22    2
#define ORIG_MOD_V22BIS 3
#define ORIG_MOD_V34    5
#define ORIG_MOD_V32BIS 6
#define ORIG_MOD_V90    4     /* PCM downstream (received), V.34 upstream (sent) */
#define ORIG_MOD_V92    7     /* PCM both ways (V.92 with PCM upstream) */
#define ORIG_MOD_BELL103  8   /* 300 bit/s FSK on Bell 103's tones, in ORIG_V21 */
#define ORIG_MOD_BELL212A 9   /* 1200 bit/s, in ORIG_V22: V.22 begun on the Bell answer tone */
#define ORIG_MOD_X2      10   /* x2: PCM downstream (received), V.34 upstream (sent) */
#define ORIG_MOD_K56     11   /* K56flex: the same */
#define ORIG_MOD_V23     13   /* V.23: by default 75 bit/s backward (tx), 1200 bit/s forward (rx) */

/* orig_cfg.modes: V.90 as the analogue modem, next to the V8_MOD_* bits
 * (the number of ANS_MODE_V90) */
#define ORIG_MODE_V90 0x10000u
/* ... and V.92 next to it (PCM upstream when the answerer offers it; the
 * number of ANS_MODE_V92) */
#define ORIG_MODE_V92 0x20000u
/* ... and the Bell modes, which V.8 cannot offer (the numbers of
 * ANS_MODE_BELL103 and ANS_MODE_BELL212A): see the header */
#define ORIG_MODE_BELL103  0x40000u
#define ORIG_MODE_BELL212A 0x80000u
/* ... and the analogue (client) sides of x2 and K56flex, V.34 their
 * upstream (the numbers of ANS_MODE_X2 and ANS_MODE_K56) */
#define ORIG_MODE_X2       0x100000u
#define ORIG_MODE_K56      0x200000u
/* orig_cfg.opts, beside X2C_OPT_* (0x1, 0x2) and K56C_OPT_* (0x10 ..
 * 0x100): V.34 without 3429 symbols a second, as before 0.8.0
 * (V90M_OPT_V34_NO_3429, 0.8.0 F19): our INFO0c says neither 3429 nor
 * that we may send it, and INFO1c projects nothing for it. V.90's and
 * V.92's V.34 upstream likewise (0.9.0): INFO0a without bits 14 and 19,
 * and INFO1a chooses 3000 or 3200 */
#define ORIG_OPT_V34_NO_3429 0x10000u
/* orig_cfg.v23_opts (a field of its own: the high bits of modes are
 * other options), the numbers of ANS_V23_OPT_*, with V8_MOD_V23 or
 * V8_MOD_V23HD:
 * half duplex; the calling end sends the forward channel; mode 1 */
#define ORIG_V23_OPT_HALF 0x01u
#define ORIG_V23_OPT_REV  0x02u
#define ORIG_V23_OPT_600  0x04u
#define ORIG_V23_MODES (V8_MOD_V23 | V8_MOD_V23HD)

/* why a call ended (orig_t.end) */
#define ORIG_END_NONE       0
#define ORIG_END_NO_TONE    1   /* no answer tone */
#define ORIG_END_NO_JM      2   /* ANSam, but no JM came back to CM */
#define ORIG_END_NO_COMMON  3   /* JM: no modulation in common (or one not built yet); V.32bis: no rate */
#define ORIG_END_NO_CARRIER 4   /* the modulation's start-up failed */
#define ORIG_END_LOST       5   /* the carrier went in data mode */
#define ORIG_END_CLEARDOWN  6   /* the answerer called for a cleardown (V.32bis R3 or E; V.34 11.7) */
#define ORIG_END_HANGUP     7   /* we cleared down (orig_cleardown, V.34 11.7) */
#define ORIG_END_RETRAIN    8   /* V.90 / V.92: a retrain failed, or one more was due past the
                                   limit (V90A_MAX_RETRAINS; the receiver's then cleared down);
                                   V.34, once connected: too many retrains in a row, or a
                                   retrain that failed (its Phase 2, or past V34O_RT_P2_MS
                                   in it; its Phases 3 and 4, the carrier lost in them
                                   included) */
#define ORIG_END_X2_FAILED  9   /* x2: the server took our marker, and the start-up did not
                                   reach data mode (no way back to V.34 after the marker) */
#define ORIG_END_K56_FAILED 10  /* K56flex: the server flagged INFO1a, and the start-up did not
                                   reach data mode */

typedef struct {
    int           level;     /* transmit RMS, 16-bit sample units */
    unsigned      modes;     /* V8_MOD_V22 | V8_MOD_V21 ... what we offer */
    int           send_ci;   /* CI before the answer tone (V.8 7.1) */
    int           max_bps;   /* V.32bis rate ceiling, bit/s; 0 = none */
    int           max_tx_bps, max_rx_bps;   /* V.34 ceilings, what we send / receive, bit/s; 0 = none */
    int           echo_delay;   /* V.34, V.90: samples from a sample handed out until its echo starts
                                   back (a driver's buffering); -1 = find it in training */
    int           law;       /* V.34 and V.90's upstream: 1 mu-law, 2 A-law when what we send
                                passes a G.711 codec (only codec values are sent), 0 linear */
    int           v90_table1; /* tests only: V.90 ignores what its DIL measured (Table 1 levels) */
    unsigned      opts;      /* X2C_OPT_* and K56C_OPT_* (from the V90M_OPT_* of a calling meaning) */
    uint8_t       v23_opts;  /* ORIG_V23_OPT_*: V.23's way (in the padding before getbit on
                                64-bit hosts) */
    v22_getbit_fn getbit;
    v22_putbit_fn putbit;
    void         *user;
} orig_cfg;

typedef struct {
    orig_cfg   cfg;
    orig_phase phase;
    int32_t    t;            /* samples in this phase (saturates) */
    int        used_v8;      /* the answerer spoke V.8 */
    int        x2_ran;       /* the x2 client ran in this call (its state stays in e.x2) */
    /* K56flex offered (on this line); V.8bis's outcome (V8R_RES_*, 0 while
     * it runs), the version our MS selected; the client ran */
    int        k56_on, k56_res, k56_ver, k56_ran;
    v8orig_t   v8;
    /* the engine after V.8, by phase: one at a time, so they share memory
     * (each start_* initialises its own). ORIG_LEGACY (Annex A) runs the
     * V.22bis and V.32bis callers together, and Bell 212A is V.22bis's */
    union {
        struct { v22bis_t v22; v32_t v32; } leg;   /* ORIG_LEGACY, ORIG_V22, ORIG_V32 */
        v34orig_t v34;                             /* ORIG_V34 */
        v90a_t    v90;                             /* ORIG_V90 */
        x2c_t     x2;                              /* ORIG_X2 */
        v8bisr_t  k56r;                            /* ORIG_V8 with K56flex offered: V.8bis */
        k56c_t    k56;                             /* ORIG_K56 */
        v23_t     v23;                             /* ORIG_V23 */
    } e;
    v21mod_t   fmod; v21demod_t fdem; arx_t uart;
    int        fbit; int32_t cd_run; int64_t cd_thresh;
    int16_t    bpf[128]; int bpos;  /* V.21 channel 2 receive band-pass history */
    int32_t    mark_run;     /* ORIG_LEGACY: how long a V.21 channel 2 mark has been heard */
    /* ORIG_LEGACY with V.32bis on offer (Annex A): the answer tone, and AA */
    uint32_t   at_ph;        /* 2100 Hz detector */
    int32_t    at_i1, at_q1, at_i2, at_q2;
    int32_t    at_on, at_off;      /* samples the tone has been there / away */
    int        aa;           /* AA goes out */
    int32_t    t_aa;         /* samples since AA began (-1: not yet) */
    int32_t    ans_rest;     /* ANS heard from the start of AA to its end (-1: not ended) */
    int32_t    t_quiet;      /* samples since ANS ended (-1: not ended) */
    int32_t    tc;           /* A.2.1.2: samples since the unscrambled binary 1 was first heard (-1: not) */
    /* Bell */
    belltone_t btone;        /* the Bell answer tone, 2225 Hz */
    tonedet_t  t2100;        /* ORIG_BELL: 2100 Hz (ANSam, ANS), which is no Bell 103 carrier;
                                ORIG_LEGACY with V.23 on offer: the V.23 answerer's mark (1300 Hz,
                                or 390 Hz with ORIG_V23_OPT_REV), or (half duplex) ANS, 2100 Hz */
    int32_t    bell_run;     /* ORIG_BELL: samples of a carrier in the Bell 103 answer channel that
                                is not 2100 Hz; ORIG_LEGACY, V.23 half duplex: samples since ANS */
    int        fsk_mod;      /* ORIG_V21: ORIG_MOD_V21 or ORIG_MOD_BELL103 */
    int        via_bell;     /* ORIG_V22: begun on the Bell answer tone (Bell 212A) */
    int        b212_failed;  /* a Bell 212A start got no answer: Bell 103 from now on */
    const int16_t *bpf_taps; /* the FSK receive band-pass: v21h_bpf or bell103h_bpf */
    int        connected, modulation, bitrate;
    int        rx_bitrate;   /* what we receive, where it may differ (V.34); 0 = as bitrate */
    int        end;          /* ORIG_END_* once phase is ORIG_FAILED */
    /* who began the retrains and renegotiations (v90m_get_restarts): the
     * engine's counts as last seen (orig_tick), ours of the retrains, and
     * V.22bis's retrain under way (WHY_* + 1, 0 none) */
    callev_t   ev;
    int        rt_seen, rt_ours_seen, rt_ours, v22_why;
    uint32_t   v22_at;       /* ... and where it began (ev's clock) */
} orig_t;
/* V.23's engine shares the union with the others, and fits in it */
typedef char orig_v23_size_check[sizeof(v23_t) <= sizeof(v90a_t) ? 1 : -1];

void    orig_init(orig_t *o, const orig_cfg *cfg);
int16_t orig_tick(orig_t *o, int16_t rx);
/* 1 while user data moves both ways: connected and not retraining */
int     orig_moving(const orig_t *o);
/* the host's fill (v90m_line_gap) in the sample given next (1) or not (0):
 * the V.90 / V.92 downstream's fill watch (v90arx_fill_host); the other
 * receivers ride a fill out by themselves */
void    orig_line_fill(orig_t *o, int on);
/* the host's slip (v90m_line_slip): delta samples inserted (> 0) or
 * dropped (< 0) at the sample rel from the one given next; the V.90 / V.92
 * PCM downstream moves back in step there (v90a_slip, 0.9.0); 0, or -1
 * (another receiver, or nothing done) */
int     orig_line_slip(orig_t *o, int delta, int32_t rel);
/* the receiver's signal to error ratio in data mode, 0.1 dB (0..600), as
 * answer_snr_db10; -1 where there is none (V.21) */
int     orig_snr_db10(const orig_t *o);
/* V.22bis at 2400 bit/s (6.4), V.32bis (7.1), V.34 (11.5.1.1), V.90 (9.5.2.1)
 * or V.92 (9.7.2.1) in data mode: start a retrain. 0, or -1 (V.90 / V.92:
 * also when V90A_MAX_RETRAINS have run without a minute of data between) */
int     orig_retrain(orig_t *o);
/* 1 while a retrain runs (connected stays 1, no data moves); a V.34 rate
 * renegotiation is not one */
int     orig_retraining(const orig_t *o);
/* retrains begun this call, by either end */
int     orig_retrains(const orig_t *o);
/* v90m_get_restarts: on the sample data stops for a rate renegotiation, who
 * began it and why (CEV_* of callev.h) */
int     orig_reneg_cev(const orig_t *o);
/* V.34, V.90, V.92, V.32bis data mode: rate renegotiation (V.34 11.6, V.90
 * 9.6.2.1, V.92 9.8.2.1, V.32bis 8.1), max_rx_bps > 0 a new ceiling for what
 * we receive (V.90 / V.92: never above the configured one; 0 keeps the
 * ceiling and designs the downstream anew on the line as it is; V.32bis: R4
 * up to the highest rate within it, both ways); cleardown (11.7, 9.7, 9.11), the
 * phase goes to ORIG_FAILED by itself with ORIG_END_HANGUP. 0, or -1 (other
 * modulations have neither) */
int     orig_renegotiate(orig_t *o, int max_rx_bps);
int     orig_cleardown(orig_t *o);
/* V.32bis: the round trip measured in the start-up (NT less the answerer's
 * 64 T); V.34: Phase 2's RTDEc. Samples; -1 where there is none */
int     orig_rtd(const orig_t *o);
/* V.34: our receiver's SNR when our last MP was made (v34dx.snr_db10), 0.1 dB,
 * 0..600; -1 otherwise (v90m_get_mp_snr; 0.8.0) */
int     orig_mp_snr_db10(const orig_t *o);
/* V.34 data mode or a rate renegotiation: the echo cancellers (v34dx_echo).
 * Returns 0, or -1 otherwise */
int     orig_v34_echo(const orig_t *o, v34dx_echo_t *e);

#endif
