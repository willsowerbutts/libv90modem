/* The link supervisor's measurements (issue #23, stage 1): every 10 ms
 * while connected, what the receiver of the modulation in force says of
 * the line, in one form for every pump (sup_meas_t). Stage 1 measures
 * only: nothing here changes what the modem does. A decision record
 * carries a copy of the last tick's. One per modem (struct v90m). */
#ifndef V90D_MODEM_SUP_H
#define V90D_MODEM_SUP_H
#include <stdint.h>
#include "v34up.h"
#include "v90a.h"
#include "../v32/v32.h"

#define SUP_NA         (-32768)     /* a figure the pump in force does not measure */
#define SUP_NONE_MS    0xFFFFu      /* since_hole_ms, hole_ms: none */
#define SUP_TICK       80           /* samples: at most one measurement each 10 ms (at the end
                                       of the host's block that passes it: v90m_process_*) */
#define SUP_HIST       50           /* the average kept for the step, one each 20 ms: 1 s */
#define SUP_HIST_SAMPLES 160
#define SUP_BEST_MS    20000u       /* the call's best counts from this far into each data mode
                                       (a start-up's equaliser and canceller still settling) */
#define SUP_LEVEL_MS   1000u        /* ... the data mode's own level, taken this far into it */
#define SUP_STEP_DB10  60           /* the average fallen this far within a second: a step */
#define SUP_LEVEL_DB10 30           /* the level moved this far from the data mode's own */
#define SUP_BELOW_DB10 60           /* the long-run watch: this far under the call's best */
#define SUP_MARGIN_DB10 30          /* wrong decisions hide noise (v34dx's Q_MARGIN_DB10): fit */

enum { SUP_PH_NONE = 0, SUP_PH_DATA, SUP_PH_RENEG, SUP_PH_RETRAIN };

/* the rungs a pump can carry out, cheapest first (sup_meas_t.rungs) */
#define SUP_RUNG_COAST      0x01u
#define SUP_RUNG_REPAIR     0x02u   /* in place: stage 3 */
#define SUP_RUNG_RENEG_SAME 0x04u
#define SUP_RUNG_RATE_DOWN  0x08u
#define SUP_RUNG_RETRAIN    0x10u
#define SUP_RUNG_RATE_UP    0x20u
#define SUP_RUNG_GIVE_UP    0x40u

/* evidence (sup_meas_t.evid; V90M_EVID_* are the same bits) */
#define SUP_EV_STEP       0x0001u   /* the average fell SUP_STEP_DB10 or more within a second */
#define SUP_EV_LEVEL      0x0002u   /* the level moved SUP_LEVEL_DB10 from the data mode's own */
#define SUP_EV_COLLAPSE   0x0004u   /* the error 12 dB or more over the rate's limit */
#define SUP_EV_DEAD       0x0008u   /* the error over -9 dB: nothing is being received */
#define SUP_EV_LOST       0x0010u   /* the signal 12 dB or more under its nominal */
#define SUP_EV_HOLE       0x0020u   /* the signal was gone (a bearer's fill) within a second */
#define SUP_EV_HOST_GAP   0x0040u   /* the host reported fill (v90m_line_gap) within a second */
#define SUP_EV_HOST_SLIP  0x0080u   /* ... a slip or a hint (v90m_line_slip, _hint) */
#define SUP_EV_FRAMES     0x0100u   /* the decoder's frame watch suspects a slip */
#define SUP_EV_B1_BAD     0x0200u   /* a B1 undecodable (decision records only) */
#define SUP_EV_TX_SLIP    0x0400u   /* (stage 2) */
#define SUP_EV_ECHO_MOVED 0x0800u   /* (stage 2) */

typedef struct {
    uint32_t ms;            /* data mode this call, ms (it stands still outside data mode) */
    uint8_t  phase;         /* SUP_PH_* */
    uint8_t  rungs;         /* SUP_RUNG_* the pump in force has */
    uint16_t evid;          /* SUP_EV_* */
    int16_t  snr_db10;      /* the receiver's error now */
    int16_t  avg_db10;      /* ... its mean: each pump's own, whose windows differ (V.34's F20
                               mse_m, 1024 symbols; V.32bis's mse_avg, some 160 ms), so a
                               step reads a little differently by pump */
    int16_t  margin_db10;   /* avg_db10 less where the rate is given up; < 0: failing. From
                               the mean in every pump (V.32bis's policy takes its margin
                               from the error now: v32_meas.margin_db10) */
    int16_t  fit_bps100;    /* the rate the mean supports, less SUP_MARGIN_DB10, 100 bit/s */
    int16_t  step_db10;     /* the mean a second ago less now; 0 with under a second of it */
    int16_t  best_db10;     /* the call's best mean (SUP_BEST_MS into each data mode on) */
    int16_t  level_db10;    /* the signal out of the equaliser against its nominal */
    uint16_t below_best_s;  /* s in a row SUP_BELOW_DB10 under best and margin_db10 < 0 */
    uint16_t run;           /* the error watch's run of bad symbols (v34up_t.run) */
    uint16_t since_hole_ms; /* since the signal was last gone; SUP_NONE_MS none (a filler
                               sets 0 for a hole now, and sup_tick runs it on) */
    uint16_t hole_ms;       /* ... how long it was gone */
    int16_t  echo_move;     /* stage 2: the echo search's verdict, samples; 0 none */
    int32_t  tx_bps, rx_bps;
} sup_meas_t;

typedef struct {
    sup_meas_t m;           /* the last tick's */
    int16_t  hist[SUP_HIST];    /* avg_db10 each SUP_HIST_SAMPLES of data mode, a ring */
    uint8_t  pos, n;        /* hist's next slot, and how many hold one */
    uint16_t level_ref_set; /* level_ref taken */
    uint32_t due;           /* samples since the last tick (the API's count) */
    uint32_t data_n;        /* samples of data mode this call (m.ms is it in ms) */
    uint32_t mode_n;        /* ... of this data mode (since the last retrain or the start-up) */
    uint32_t hist_due;      /* ... since hist's last entry */
    uint32_t below_n;       /* ... in a row under best (below_best_s) */
    uint32_t gap_age, slip_age;     /* samples since the host's last report; SUP_AGE_NONE none */
    unsigned gaps, slips;   /* the host's report counts as last seen */
    int16_t  level_ref;     /* this data mode's own level (SUP_LEVEL_MS in) */
    uint16_t pad;
} sup_t;
#define SUP_AGE_NONE 0xFFFFFFFFu

void sup_init(sup_t *s);
/* raw: the pump's own figures now (phase, rungs, rates and what a
 * sup_from_* filled; the rest SUP_NA); n: the samples since the last tick;
 * gaps, slips: the host's report counts (v90m_line_events) */
void sup_tick(sup_t *s, const sup_meas_t *raw, uint32_t n, unsigned gaps, unsigned slips);
/* raw with no figures (every one SUP_NA, none of the evidence) */
void sup_raw_clear(sup_meas_t *m);
/* the fillers: V.34's receiver (v34dx, p34d, x2d, k56d), V.32bis's, the
 * V.90 / V.92 caller's PCM downstream */
void sup_from_v34up(sup_meas_t *m, const v34up_t *u, int sym_rate);
void sup_from_v32(sup_meas_t *m, const v32_t *v);
void sup_from_v90a(sup_meas_t *m, const v90a_t *a);

#endif
