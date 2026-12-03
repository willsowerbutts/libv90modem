/* See orig.h. */
#include <string.h>
#include "orig.h"
#include "clock.h"
#include "v21h_bpf.h"
#include "bell103h_bpf.h"
#include "probe.h"
#include "sintab.h"

#define FS 8000
#define MS(ms) ((int32_t)(ms) * 8)

/* orig_cfg.modes: every ORIG_MODE_* is one bit of its own, above the
 * V8_MOD_* bits; a new one goes in both lists */
#define ORIG_MODES_OR (ORIG_MODE_V90 | ORIG_MODE_V92 | ORIG_MODE_BELL103 | ORIG_MODE_BELL212A)
#define ORIG_MODES_SUM ((unsigned long long)ORIG_MODE_V90 + ORIG_MODE_V92 + ORIG_MODE_BELL103 + ORIG_MODE_BELL212A)
typedef char orig_modes_distinct[ORIG_MODES_SUM == ORIG_MODES_OR && !(ORIG_MODES_OR & 0xFFFFu) ? 1 : -1];

#define LEGACY_MS      10000   /* after ANS: how long to wait for V.22bis or V.21 */
#define V22_TOTAL_MS   30000   /* give up on a V.22bis start-up */
#define V21_WAIT_MS    20000
#define V21_CD_ON_MS     100   /* as in modem/answer.c */
#define V21_MARK_MS      300   /* after ANS: a steady channel 2 mark this long is a V.21 answerer */
#define CD_LOSS_MS       400
#define V21_CD_AMP       110   /* carrier detect, peak amplitude (about -43 dBm0) */
#define V32_TOTAL_MS   60000   /* give up on a V.32bis start-up (its every wait has its own time-out too) */
#define V34_TOTAL_MS   60000   /* the same for V.34, retrains in Phase 2 included */
#define V90_TOTAL_MS   60000   /* the same for V.90 (its own limits come first) */
#define X2_TOTAL_MS    60000   /* the same for x2, from the server's L1 (its own limits come first) */
/* V.32bis Annex A (see orig.h) */
#define AA_AFTER_MS      600   /* AA once ANS has been heard 1 s: v8orig needed 400 ms or more of it to tell ANS */
#define ANS_OFF_MS        40   /* ANS is over when away this long (the gaps of its phase reversals are shorter) */
#define AA_GIVEUP_MS    1500   /* after ANS, nothing but perhaps V.21: AA stops (V.21 on offer) */
#define ANS_LONG_MS      800   /* A.2.1.3 */
#define TC_MS           3100   /* A.2.1.2: Tc, more than 3100 ms */
/* Bell (see orig.h) */
#define BELL_WAIT_MS   30000   /* ORIG_BELL: give up */
#define BELL103_CD_MS    150   /* only 103 offered: a carrier this long in its answer channel */
#define BELL103_LATE_MS 6000   /* 212A offered too: the same carrier this long without 2225 Hz */
#define B212_WAIT_MS    3000   /* Bell 212A started: no 1200 bit/s answer by then -> Bell 103 */
#define BELL_2100 ((uint32_t)(((uint64_t)2100 << 32) / FS))
/* V.23 after ANS (orig.h): the answerer's mark, 1300 Hz on the forward
 * channel (390 Hz on the backward one when we send forward), this long in
 * 10 ms blocks; half duplex: ANS gone this long (with nothing else on
 * offer, else after LEGACY_MS); the answerer has this long to bring its
 * V.23 start through */
#define V23_1300 ((uint32_t)(((uint64_t)V23H_MARK << 32) / FS))
#define V23_390  ((uint32_t)(((uint64_t)V23L_MARK << 32) / FS))
#define V23_TONE_BLOCKS   30
#define V23_ANS_GONE_MS  100
#define V23_WAIT_MS    20000
#if V21H_BPF_N != BELL103H_BPF_N
#error "the two FSK receive band-passes share one loop"
#endif
/* the x2 client shares the union and is no larger than its largest member
 * (V.90's): orig_t keeps its size. A client that grows past it is named
 * growth of orig_t (0.8.0 plan, "Memory and ABI") */
typedef char orig_check_x2c[sizeof(x2c_t) <= sizeof(v90a_t) ? 1 : -1];
/* ... and so is the K56flex client */
typedef char orig_check_k56c[sizeof(k56c_t) <= sizeof(v90a_t) ? 1 : -1];

static void fail(orig_t *o, int why) { o->phase = ORIG_FAILED; o->connected = 0; o->end = why; o->t = 0; }

static void start_v22(orig_t *o)
{
    v22m_init(&o->e.leg.v22, V22_CALLER, 1, o->cfg.level, o->cfg.getbit, o->cfg.putbit, o->cfg.user);
    o->cd_run = 0;
    o->phase = ORIG_V22; o->t = 0;
}

/* V.32bis (6.1): the calling modem, sending AA from now on. One rate both
 * ways: the ceiling of our configuration. */
static void start_v32(orig_t *o)
{
    static const int rate[V32_NRATES] = { 4800, 7200, 9600, 12000, 14400 };
    v32_cfg c;
    int i;
    memset(&c, 0, sizeof c);
    c.level = o->cfg.level;
    c.rates = V32_R4800;
    for (i = 1; i < V32_NRATES; i++) if (o->cfg.max_bps <= 0 || rate[i] <= o->cfg.max_bps) c.rates |= 1u << i;
    c.getbit = o->cfg.getbit; c.putbit = o->cfg.putbit; c.user = o->cfg.user;
    v32_init_call(&o->e.leg.v32, &c);
}

/* V.34 (11.2.1.1.1): INFO0c now, the 75 ms of silence after CJ being over */
static void start_v34(orig_t *o)
{
    v34orig_cfg c;
    memset(&c, 0, sizeof c);
    c.level = o->cfg.level;
    c.law = o->cfg.law;
    c.io_delay = o->cfg.echo_delay;
    c.max_tx_rate = o->cfg.max_tx_bps; c.max_rx_rate = o->cfg.max_rx_bps;
    c.getbit = o->cfg.getbit; c.putbit = o->cfg.putbit; c.user = o->cfg.user;
    /* K56flex agreed: INFO1c carries the client's flag (k56-facts.md "Phase 2") */
    if (o->k56_res == V8R_RES_AGREED) c.k56_off = k56c_info1c_off(o->cfg.law == 2);
    /* 3429 (0.8.0 F19) by default, not with ORIG_OPT_V34_NO_3429 (nor
     * once K56flex is agreed: p2call) */
    c.sr_mask = (o->cfg.opts & ORIG_OPT_V34_NO_3429) ? P2N_SR_2400 | P2N_SR_3000 | P2N_SR_3200 : 0;
    v34orig_init(&o->e.v34, &c);
    o->phase = ORIG_V34; o->t = 0;
}

/* K56flex (modem/k56c.h): V.34's Phase 2 has ended with the server's flagged
 * INFO1a; what the client needs of Phase 2 is copied before the union is
 * given to it */
static void start_k56(orig_t *o)
{
    k56c_cfg c;
    const p2call_t *p = &o->e.v34.p2;
    memset(&c, 0, sizeof c);
    c.level = o->cfg.level;
    c.alaw = k56c_info1a_alaw(p->info1a.freq_off);
    c.opts = o->cfg.opts;
    c.version = o->k56_ver;
    c.rtd = p->rtd;
    c.sym_rate = p->sym_rate;
    c.tx_hi_carrier = p->tx_hi_carrier; c.tx_preemph = p->tx_preemph; c.tx_pwr_red = p->tx_pwr_red;
    c.md_len = p->md_len;
    c.max_tx_bps = o->cfg.max_tx_bps; c.max_rx_bps = o->cfg.max_rx_bps;
    c.getbit = o->cfg.getbit; c.putbit = o->cfg.putbit; c.user = o->cfg.user;
    k56c_init(&o->e.k56, &c);
    o->k56_ran = 1;
    o->phase = ORIG_K56; o->t = 0;
}

/* V.90 (9.2.2.1.1): INFO0a now, the 75 ms of silence after CJ being over */
static void start_v90(orig_t *o)
{
    v90a_cfg c;
    memset(&c, 0, sizeof c);
    c.level = o->cfg.level;
    c.law = o->cfg.law;
    c.echo_delay = o->cfg.echo_delay;  /* (-1: measured in Phase 3) */
    c.max_tx_bps = o->cfg.max_tx_bps; c.max_rx_bps = o->cfg.max_rx_bps;
    c.table1 = o->cfg.v90_table1;
    c.v92 = (o->cfg.modes & ORIG_MODE_V92) != 0;    /* PCM upstream if the answerer offers it */
    /* the V.34 upstream at 3429 (0.9.0) by default, not with ORIG_OPT_V34_NO_3429 */
    c.sr_mask = (o->cfg.opts & ORIG_OPT_V34_NO_3429) ? P2N_SR_3000 | P2N_SR_3200 : 0;
    c.getbit = o->cfg.getbit; c.putbit = o->cfg.putbit; c.user = o->cfg.user;
    v90a_init(&o->e.v90, &c);
    o->phase = ORIG_V90; o->t = 0;
}

/* x2 (modem/x2c.h): V.34's Phase 2 has reached the server's L1 and its
 * INFO0a is an x2 server's. The marker goes out 170 ms after that L1
 * began: the server's Tone A reversal (t_rev2, at the line), its 10 ms of
 * Tone A, then L1. What x2c needs of Phase 2 is copied before the union
 * is given to it */
static void start_x2(orig_t *o)
{
    x2c_cfg c;
    const p2call_t *p = &o->e.v34.p2;
    memset(&c, 0, sizeof c);
    c.level = o->cfg.level;
    c.alaw = o->cfg.law == 2;
    c.opts = o->cfg.opts;
    c.rtd = p->rtd;
    c.mark_in = p->t_rev2 + 80 + X2C_MARK_MS * 8 - p->now;
    if (c.mark_in < 0) c.mark_in = 0;
    c.max_tx_bps = o->cfg.max_tx_bps; c.max_rx_bps = o->cfg.max_rx_bps;
    c.getbit = o->cfg.getbit; c.putbit = o->cfg.putbit; c.user = o->cfg.user;
    x2c_init(&o->e.x2, &c);
    o->x2_ran = 1;
    o->phase = ORIG_X2; o->t = 0;
}

/* why an x2 call ended (once the marker is out there is no way back) */
static int x2_end(const orig_t *o)
{
    switch (o->e.x2.error) {
    case X2C_ERR_RETRAIN: case X2C_ERR_RETRAINS: return o->connected ? ORIG_END_RETRAIN : ORIG_END_X2_FAILED;
    default: return o->connected ? ORIG_END_LOST : ORIG_END_X2_FAILED;
    }
}

/* why a V.90 call ended */
static int v90_end(const orig_t *o)
{
    switch (o->e.v90.error) {
    case V90A_ERR_CLEARDOWN: return ORIG_END_CLEARDOWN;
    case V90A_ERR_HANGUP: return ORIG_END_HANGUP;
    case V90A_ERR_RETRAINS: return ORIG_END_RETRAIN;
    case V90A_ERR_RATE: return o->connected ? ORIG_END_LOST : ORIG_END_NO_COMMON;
    default: return o->connected ? ORIG_END_LOST : ORIG_END_NO_CARRIER;
    }
}

/* why a V.34 call ended */
static int v34_end(const orig_t *o)
{
    switch (o->e.v34.error) {
    case V34O_ERR_CLEARDOWN: return ORIG_END_CLEARDOWN;
    case V34O_ERR_HANGUP: return ORIG_END_HANGUP;
    case V34O_ERR_RETRAINS: return o->connected ? ORIG_END_RETRAIN : ORIG_END_NO_CARRIER;
    case V34O_ERR_PHASE2:
        /* nothing to offer in INFO1c, or an INFO1a we cannot follow */
        if (!o->connected && o->e.v34.p2.error == P2L_ERR_NO_RATE) return ORIG_END_NO_COMMON;
        /* connected: only a retrain has a Phase 2 (as V.90's, V90A_ERR_RETRAINS) */
        return o->connected ? ORIG_END_RETRAIN : ORIG_END_NO_CARRIER;
    default: return o->connected ? ORIG_END_LOST : ORIG_END_NO_CARRIER;
    }
}

/* why a V.32bis call ended */
static int v32_end(const orig_t *o)
{
    if (o->e.leg.v32.error == V32_ERR_NO_RATE)
        /* our R2 asked for the cleardown (nothing in common), or the answerer's R3 / E did */
        return o->e.leg.v32.r2_word && !v32_word_rates(o->e.leg.v32.r2_word) ? ORIG_END_NO_COMMON : ORIG_END_CLEARDOWN;
    return o->connected ? ORIG_END_LOST : ORIG_END_NO_CARRIER;
}

/* Annex A: ANS (2100 Hz, -43 dBm0 or more: as v32_aadet's 1800 Hz) and AA */
static void annex_a(orig_t *o, int16_t rx)
{
    int32_t c, s;
    int64_t pw;
    o->at_ph += (uint32_t)(((uint64_t)2100 << 32) / FS);
    s = sintab[(o->at_ph >> 22) & SIN_MASK];
    c = sintab[((o->at_ph >> 22) + SIN_N / 4) & SIN_MASK];
    /* to 0 Hz, two one-pole low-passes of about 20 Hz: our own AA, 300 Hz
     * away, is more than 40 dB down */
    o->at_i1 += (((rx * c) >> 7) - o->at_i1) >> 6;
    o->at_q1 += (((rx * s) >> 7) - o->at_q1) >> 6;
    o->at_i2 += (o->at_i1 - o->at_i2) >> 6;
    o->at_q2 += (o->at_q1 - o->at_q2) >> 6;
    pw = (int64_t)o->at_i2 * o->at_i2 + (int64_t)o->at_q2 * o->at_q2;
    if (pw > ((int64_t)157 * 157 / 4) << 16) { if (o->at_on < MS(60000)) o->at_on++; o->at_off = 0; }
    else if (o->at_off < MS(60000)) o->at_off++;
    if (o->t_aa >= 0 && o->t_aa < MS(60000)) o->t_aa++;
    if (o->t_quiet < 0) {
        if (o->at_off >= MS(ANS_OFF_MS)) {
            /* A.2.1.3: the timer of the rest of ANS stops at its end */
            o->t_quiet = o->at_off;
            if (o->t_aa >= 0) o->ans_rest = o->t_aa - o->at_off;
        }
    } else if (o->t_quiet < MS(60000)) o->t_quiet++;
    /* A.2.1.3: AA once ANS has been there for 1 s */
    if (o->t_aa < 0 && o->t_quiet < 0 && o->at_on >= MS(AA_AFTER_MS)) { o->aa = 1; o->t_aa = 0; }
    /* neither AC nor V.22bis after ANS: a V.21 answerer's mark is in
     * channel 2, where AA's 1800 Hz would drown it */
    if (o->aa && (o->cfg.modes & (V8_MOD_V21 | ORIG_V23_MODES)) && o->tc < 0 && o->t_quiet >= MS(AA_GIVEUP_MS)) o->aa = 0;
}

/* V.21 receiver on channel 2: what the answerer sends */
static void v21_rx_init(orig_t *o)
{
    v21demod_init(&o->fdem, V21H_MARK, V21H_SPACE, FS, 300);
    arx_init(&o->uart, FS, 300);
    o->cd_thresh = v21demod_energy_of(&o->fdem, V21_CD_AMP);
    for (o->bpos = 0; o->bpos < 128; o->bpos++) o->bpf[o->bpos] = 0;
    o->bpos = 0; o->bpf_taps = v21h_bpf;
}

/* the Bell 103 receiver on the answer channel, 2225 / 2025 Hz */
static void bell_rx_init(orig_t *o)
{
    v21demod_init(&o->fdem, BELL103_A_MARK, BELL103_A_SPACE, FS, 300);
    arx_init(&o->uart, FS, 300);
    o->cd_thresh = v21demod_energy_of(&o->fdem, V21_CD_AMP);
    for (o->bpos = 0; o->bpos < 128; o->bpos++) o->bpf[o->bpos] = 0;
    o->bpos = 0; o->bpf_taps = bell103h_bpf;
}

static void start_v21(orig_t *o)
{
    /* peak amplitude of a sine with the configured RMS */
    v21mod_init(&o->fmod, V21L_MARK, V21L_SPACE, FS, 300, (int16_t)(o->cfg.level * 181 / 128));
    if (o->phase != ORIG_LEGACY) v21_rx_init(o);     /* in ORIG_LEGACY it has been listening already */
    o->fbit = 1; o->cd_run = 0; o->fsk_mod = ORIG_MOD_V21;
    o->phase = ORIG_V21; o->t = 0;
}

/* V.23 (modem/v23, in e.v23): half from V.8's V.23 half-duplex mode, or
 * from ORIG_V23_OPT_HALF without V.8. By default we send the backward
 * channel (a videotex terminal) and receive the forward one; with
 * ORIG_V23_OPT_REV the other way round. We listen first: the answerer's
 * carrier at mark for 450 ms, then ours (modem/v23.h). */
static void start_v23(orig_t *o, int half, int listen_first)
{
    v23_cfg c;
    c.plan = half ? V23_HALF : (o->cfg.v23_opts & ORIG_V23_OPT_REV) ? V23_SEND_FWD : V23_SEND_BWD;
    c.start = V23_START_LISTEN;
    c.answering = 0;
    c.mode1 = (o->cfg.v23_opts & ORIG_V23_OPT_600) != 0;
    c.v8 = o->used_v8;
    c.listen_first = listen_first;
    c.amp = (int16_t)(o->cfg.level * 181 / 128);
    c.wait = MS(V23_WAIT_MS);
    /* the line's round trip, where the host gave one (echo_delay) */
    c.rt = o->cfg.echo_delay > 0 ? o->cfg.echo_delay : 0;
    c.getbit = o->cfg.getbit; c.putbit = o->cfg.putbit; c.user = o->cfg.user;
    v23_init(&o->e.v23, &c);
    o->connected = 0;
    o->phase = ORIG_V23; o->t = 0;
}

/* Bell 103 (orig.h): our mark, 1270 Hz, from now on */
static void start_b103(orig_t *o)
{
    v21mod_init(&o->fmod, BELL103_O_MARK, BELL103_O_SPACE, FS, 300, (int16_t)(o->cfg.level * 181 / 128));
    if (o->phase != ORIG_BELL) bell_rx_init(o);     /* in ORIG_BELL it has been listening already */
    o->fbit = 1; o->cd_run = 0; o->fsk_mod = ORIG_MOD_BELL103;
    o->connected = 0;
    o->phase = ORIG_V21; o->t = 0;
}

/* Bell 212A (orig.h): the V.22 caller at 1200 bit/s, its scrambled ones now */
static void start_b212(orig_t *o)
{
    v22m_init(&o->e.leg.v22, V22_CALLER, 0, o->cfg.level, o->cfg.getbit, o->cfg.putbit, o->cfg.user);
    v22tx_set_mode(&o->e.leg.v22.tx, V22_TX_SB1_1200);
    o->e.leg.v22.state = V22S_TRAIN;
    o->via_bell = 1;
    o->cd_run = 0;
    o->phase = ORIG_V22; o->t = 0;
}

/* the Bell answer tone has been heard: 212A if offered (and not tried), else 103 */
static void bell_on_tone(orig_t *o)
{
    if ((o->cfg.modes & ORIG_MODE_BELL212A) && !o->b212_failed) start_b212(o);
    else start_b103(o);
}

#define BELL_MODES (ORIG_MODE_BELL103 | ORIG_MODE_BELL212A)
/* something V.8 can offer (CM): a V.8 modulation mode, or PCM */
static int v8_offer(const orig_t *o) { return (o->cfg.modes & (0xFFFFu | ORIG_MODE_V90)) != 0; }

/* only Bell offered, and a 2100 Hz answer tone heard: wait for a Bell answerer */
static void start_bell_wait(orig_t *o)
{
    bell_rx_init(o);
    tonedet_init(&o->t2100, BELL_2100);
    o->bell_run = 0;
    o->phase = ORIG_BELL; o->t = 0;
}

/* V.8 as configured; k56: K56flex agreed by V.8bis, so a CM with V.34 and
 * no PCM (a JM that selects V.90 would take the client off K56flex,
 * k56-facts.md "Phase 2"), not an x2 client's, and no CI */
static void v8_setup(orig_t *o, int k56)
{
    const orig_cfg *cfg = &o->cfg;
    v8orig_cfg vc;
    memset(&vc, 0, sizeof vc);
    vc.amp = (int16_t)(cfg->level * 181 / 128);
    vc.local.call_function = V8_CALLF_DATA;
    vc.local.modes = (uint16_t)cfg->modes;
    vc.local.n_mod_octets = 3;
    /* LAPM offered: the library has V.42 (V.8 6.4) */
    vc.local.has_prot = 1; vc.local.prot = V8_PROT_LAPM;
    if (k56) vc.local.modes = (uint16_t)(vc.local.modes | V8_MOD_V34);
    if ((cfg->modes & ORIG_MODE_V90) && !k56) {
        /* V.90 9.1.1: the analogue modem, PCM in CM; V.34 is its upstream */
        vc.local.has_pcm = 1; vc.local.pcm = V8_PCM_ANALOG;
        vc.local.modes = (uint16_t)(vc.local.modes | V8_MOD_V34);
        /* V.8 6.3 and 7.3: with the PCM category the PSTN access category
         * "shall also be present": an analogue connection, not cellular
         * (0x0d, as the real V.90 / V.92 callers send it) */
        vc.local.has_access = 1; vc.local.access = 0;
    }
    /* an x2 client's CM (spec X6): the carrier inverted after each */
    vc.x2_cm = (cfg->modes & ORIG_MODE_X2) != 0 && !k56;
    /* CI says "a V.8 modem calls": not when only Bell is on offer, nor with
     * K56flex offered (its V.8bis comes first: [OURS]) */
    vc.send_ci = cfg->send_ci && (cfg->modes & (0xFFFFu | ORIG_MODE_V90)) && !o->k56_on;
    v8orig_init(&o->v8, &vc);
}

void orig_init(orig_t *o, const orig_cfg *cfg)
{
    memset(o, 0, sizeof *o);
    o->cfg = *cfg;
    /* K56flex (modem/k56c.h): V.8bis as the responding station first; on an
     * A-law line only with its option */
    o->k56_on = (cfg->modes & ORIG_MODE_K56) && (cfg->modes & V8_MOD_V34) && (cfg->law != 2 || (cfg->opts & K56C_OPT_ALAW));
    v8_setup(o, 0);
    if (o->k56_on) {
        int vers = (cfg->opts & K56C_OPT_V1_ONLY) ? V8B_VERS_1 : (cfg->opts & K56C_OPT_V1) ? V8B_VERS_BOTH : V8B_VERS_2;
        v8bisr_init(&o->e.k56r, (int16_t)(cfg->level * 181 / 128), vers, cfg->law == 2);
    }
    if (cfg->modes & BELL_MODES) belltone_init(&o->btone, 0);
    o->phase = ORIG_V8;
}

/* Keep the echo of our own channel 1 (980 / 1180 Hz) out of the channel 2
 * receiver (modem/v21h_bpf.h: 1650 / 1850 Hz pass, 980 Hz 56 dB down); in
 * Bell 103 our 1070 / 1270 Hz out of the 2025 / 2225 Hz receiver
 * (modem/bell103h_bpf.h, 57 dB down). */
static int16_t v21_bandpass(orig_t *o, int16_t x)
{
    int32_t acc = 0;
    int k;
    o->bpf[o->bpos] = x;
    for (k = 0; k < V21H_BPF_N; k++) acc += (int32_t)o->bpf[(o->bpos - k) & 127] * o->bpf_taps[k] >> 4;
    o->bpos = (o->bpos + 1) & 127;
    acc >>= 11;
    return (int16_t)(acc > 32767 ? 32767 : acc < -32768 ? -32768 : acc);
}

/* one sample of the channel 2 receiver: the line level, 1 under the squelch */
static int v21_rx(orig_t *o, int16_t rx, int *carrier)
{
    int level = v21demod_tick(&o->fdem, v21_bandpass(o, rx));
    *carrier = o->fdem.energy >= o->cd_thresh;
    return *carrier ? level : 1;
}

static int16_t tick_v21(orig_t *o, int16_t rx)
{
    int carrier, level = v21_rx(o, rx, &carrier), c, done, i;
    int16_t out;
    if (!carrier) {
        if (o->cd_run > 0) o->cd_run = 0;
        if (o->connected && --o->cd_run < -MS(CD_LOSS_MS)) { fail(o, ORIG_END_LOST); return 0; }
    } else {
        if (o->cd_run < 0) o->cd_run = 0;
        if (o->cd_run < MS(V21_CD_ON_MS)) o->cd_run++;
        else if (!o->connected) { o->connected = 1; o->modulation = o->fsk_mod; o->bitrate = 300; }
    }
    c = arx_tick(&o->uart, level);
    if (c >= 0 && o->connected) {            /* hand the character on as start-stop bits */
        o->cfg.putbit(o->cfg.user, 0);
        for (i = 0; i < 8; i++) o->cfg.putbit(o->cfg.user, (c >> i) & 1);
        o->cfg.putbit(o->cfg.user, 1);
    }
    out = v21mod_tick(&o->fmod, o->fbit, &done);
    if (done) o->fbit = o->connected ? (o->cfg.getbit(o->cfg.user) & 1) : 1;
    if (!o->connected && o->t > MS(V21_WAIT_MS)) fail(o, ORIG_END_NO_CARRIER);
    return out;
}

static int16_t tick_v23(orig_t *o, int16_t rx)
{
    v23_t *v = &o->e.v23;
    int16_t out = v23_tick(v, rx);
    if (v->state == V23S_FAILED) { fail(o, v->end == V23_END_LOST ? ORIG_END_LOST : ORIG_END_NO_CARRIER); return 0; }
    if (v->connected && !o->connected) {
        o->connected = 1; o->modulation = ORIG_MOD_V23;
        o->bitrate = v->tx_bps; o->rx_bitrate = v->rx_bps;
    }
    return out;
}

/* v90m_get_restarts: the engine's retrains (total, ours of them) since last
 * seen, the far end's and ours (why: WHY_*). One engine a call, its counts
 * from 0 */
static void ev_retrains_at(orig_t *o, int total, int ours, int why, uint32_t at)
{
    int d = total - o->rt_seen, d_ours = ours - o->rt_ours_seen;
    if (d <= 0) return;
    o->rt_seen = total; o->rt_ours_seen = ours;
    for (; d > d_ours; d--) callev_retrain_at(&o->ev, WHY_FAR, at);
    for (; d > 0; d--) { callev_retrain_at(&o->ev, why, at); o->rt_ours++; }
}
static void ev_retrains(orig_t *o, int total, int ours, int why) { ev_retrains_at(o, total, ours, why, o->ev.now); }
/* ... with one why for every new one (V.22bis, V.32bis), begun at the clock at */
static void ev_retrains_why(orig_t *o, int total, int why, uint32_t at)
{
    int d = total - o->rt_seen;
    if (d > 0) ev_retrains_at(o, total, o->rt_ours_seen + (why != WHY_FAR ? d : 0), why, at);
}

/* V.22bis's retrains: one counts as it ends; who began it is the state
 * that began it, our S1 (retrain_send) or the far end's heard, and it
 * began there */
static void v22_retrains(orig_t *o)
{
    if (o->e.leg.v22.retraining && !o->v22_why) {
        o->v22_why = 1 + (o->e.leg.v22.state == V22S_S1_RX ? WHY_FAR : WHY_OURS);
        o->v22_at = o->ev.now;
    }
    if (o->e.leg.v22.retrains != o->rt_seen)
        ev_retrains_why(o, o->e.leg.v22.retrains, o->v22_why ? o->v22_why - 1 : WHY_OURS, o->v22_why ? o->v22_at : o->ev.now);
    if (!o->e.leg.v22.retraining) o->v22_why = 0;
}

/* ORIG_LEGACY: listening for which modulation a pre-V.8 answerer starts */
static int16_t tick_legacy(orig_t *o, int16_t rx)
{
    int16_t tx = 0;
    /* V.22bis: its caller is silent until the answerer's unscrambled
     * binary 1 (6.3.1.1), so it runs as it is; V.21: a steady mark on
     * channel 2 while there is no V.22bis carrier. With V.32bis: Annex A
     * (orig.h) */
    int carrier, level = v21_rx(o, rx, &carrier), v32 = (o->cfg.modes & V8_MOD_V32) != 0;
    int v23 = (o->cfg.modes & ORIG_V23_MODES) != 0, half = (o->cfg.v23_opts & ORIG_V23_OPT_HALF) != 0;
    if ((o->cfg.modes & BELL_MODES) && belltone_tick(&o->btone, rx)) { bell_on_tone(o); return tx; }
    if (v32) {
        int16_t t32 = v32_tick(&o->e.leg.v32, rx);
        annex_a(o, rx);
        /* A.2.1.1, A.2.1.3: AC (64 T of it), or already its reversal */
        if (o->e.leg.v32.state != V32S_FAILED && (o->e.leg.v32.rx.ac_run >= 2 * 64 || o->e.leg.v32.state != V32S_C_AA)) {
            o->aa = 1;
            o->phase = ORIG_V32; o->t = 0;
            return t32;
        }
        if (o->aa) tx = t32;
        if (o->tc >= 0 && o->tc < MS(60000)) o->tc++;
    }
    if (o->cfg.modes & V8_MOD_V22) {
        /* A.2.1.2: during Tc the V.22bis caller waits; then it hears
         * the unscrambled binary 1 for 155 ms once more */
        if (v32 && o->tc == MS(TC_MS - 155)) v22m_init(&o->e.leg.v22, V22_CALLER, 1, o->cfg.level, o->cfg.getbit, o->cfg.putbit, o->cfg.user);
        if (!v32 || o->tc < 0 || o->tc >= MS(TC_MS - 155)) tx += v22m_tick(&o->e.leg.v22, rx);
        /* it is V.22bis once its caller has heard 155 ms of the
         * unscrambled binary 1 and left V22S_WAIT (its carrier flag
         * alone also rises on a V.21 channel 2 mark) */
        if (o->e.leg.v22.state != V22S_WAIT) {
            if (v32 && o->tc < 0 && !(o->t_aa >= 0 && (o->ans_rest < 0 || o->ans_rest > MS(ANS_LONG_MS)))) {
                /* A.2.1.3 with ANS no longer than 800 ms from the
                 * start of AA, or no AA at all: A.2.1.2, Tc (the
                 * V.22bis caller waits again, held) */
                o->tc = 0;
                v22m_init(&o->e.leg.v22, V22_CALLER, 1, o->cfg.level, o->cfg.getbit, o->cfg.putbit, o->cfg.user);
            } else {
                /* AA stops (the V.32bis caller is left), 456 ms of
                 * silence, S1 (v22m) */
                o->cd_run = 0;
                o->phase = ORIG_V22;                              /* the start-up goes on */
                return tx;
            }
        }
    }
    /* (the V.23 forward mark, 1300 Hz, is near enough to channel 2 to look
     * like its mark to that receiver) */
    if (carrier && level == 1 && !(v32 && o->aa) && !(v23 && !half && o->t2100.blocks > 0)) o->mark_run++; else o->mark_run = 0;
    if ((o->cfg.modes & V8_MOD_V21) && o->mark_run >= MS(V21_MARK_MS)) { start_v21(o); return tx; }
    if (v23) {
        /* V.23 (orig.h): its answerer's mark held, or (half duplex, an
         * answerer silent until it has something to say) ANS gone */
        int heard = tonedet_tick(&o->t2100, rx);
        if (!half) {
            if (heard && o->t2100.blocks >= V23_TONE_BLOCKS) { start_v23(o, 0, 0); return tx; }
        } else {
            if (o->t2100.blocks > 0) o->bell_run = 0;
            else if (o->bell_run < MS(60000)) o->bell_run++;
            /* nothing else offered: at once; else once the others had their time */
            if ((!(o->cfg.modes & (V8_MOD_V32 | V8_MOD_V22 | V8_MOD_V21)) && o->bell_run >= MS(V23_ANS_GONE_MS))
                || o->t > MS(LEGACY_MS)) { start_v23(o, 1, o->t > MS(LEGACY_MS)); return tx; }
        }
    }
    if (o->t > MS(LEGACY_MS)) fail(o, ORIG_END_NO_CARRIER);
    return tx;
}

int16_t orig_tick(orig_t *o, int16_t rx)
{
    int16_t tx = 0;
    o->t = clk_sat_inc(o->t);
    switch (o->phase) {
    case ORIG_V8:
        /* K56flex offered: V.8bis as the responding station while V.8 listens
         * for its answer tone (whichever comes first) */
        if (o->k56_on && !o->k56_res) {
            int16_t rtx;
            v8r_state st = v8bisr_tick(&o->e.k56r, rx, &rtx);
            if (st == V8R_DONE) {
                o->k56_res = o->e.k56r.result;
                o->k56_ver = o->e.k56r.ms_ver;
                if (o->k56_res == V8R_RES_AGREED) v8_setup(o, 1);    /* V.8 afresh, for K56flex */
                break;
            }
            if (st != V8R_LISTEN && st != V8R_SEG2) { tx = rtx; (void)v8orig_tick(&o->v8, rx, &rtx); break; }
            /* the answer tone first: no V.8bis */
            if (o->v8.state != V8O_LISTEN) o->k56_res = V8R_RES_NO_CL;
        }
        /* Bell offered: 2225 Hz before a 2100 Hz tone was told is a pre-V.8
         * Bell answerer */
        if ((o->cfg.modes & BELL_MODES) && o->v8.state == V8O_LISTEN && belltone_tick(&o->btone, rx)) {
            bell_on_tone(o);
            break;
        }
        if (v8orig_tick(&o->v8, rx, &tx) != V8O_DONE) {
            /* ANSam, but nothing to offer in CM: no V.8 (orig.h, 3.) */
            if (o->v8.state == V8O_TE && !v8_offer(o)) { start_bell_wait(o); tx = 0; }
            break;
        }
        switch (o->v8.result) {
        case V8O_RES_ANS:
            if (!v8_offer(o)) { start_bell_wait(o); break; }
            /* a pre-V.8 answerer: listen for which modulation it starts */
            if (o->cfg.modes & V8_MOD_V22) v22m_init(&o->e.leg.v22, V22_CALLER, 1, o->cfg.level, o->cfg.getbit, o->cfg.putbit, o->cfg.user);
            v21_rx_init(o);
            if (o->cfg.modes & ORIG_V23_MODES) {
                /* V.23: the answerer's mark (ours to answer), or ANS for its end */
                tonedet_init(&o->t2100, (o->cfg.v23_opts & ORIG_V23_OPT_HALF) ? BELL_2100
                                        : (o->cfg.v23_opts & ORIG_V23_OPT_REV) ? V23_390 : V23_1300);
                o->bell_run = 0;
            }
            o->mark_run = 0;
            if (o->cfg.modes & V8_MOD_V32) {
                /* Annex A: the V.32bis caller listens for AC from now on;
                 * what it sends goes out once AA is due */
                start_v32(o);
                o->aa = 0; o->t_aa = -1; o->ans_rest = -1; o->t_quiet = -1; o->tc = -1;
                o->at_on = o->at_off = 0;
            }
            o->phase = ORIG_LEGACY; o->t = 0;
            break;
        case V8O_RES_OK:
            o->used_v8 = 1;
            if (o->v8.selected == V8_SEL_V90 && (o->cfg.modes & ORIG_MODE_V90)) start_v90(o);
            else if (o->v8.selected == 1 && (o->cfg.modes & V8_MOD_V34)) start_v34(o);
            else if (o->v8.selected == 3 && (o->cfg.modes & V8_MOD_V32)) {
                start_v32(o);
                o->aa = 1;
                o->phase = ORIG_V32; o->t = 0;
            }
            else if (o->v8.selected == 4 && (o->cfg.modes & V8_MOD_V22)) start_v22(o);
            else if (o->v8.selected == 10 && (o->cfg.modes & V8_MOD_V23)) start_v23(o, 0, 0);
            else if (o->v8.selected == 11 && (o->cfg.modes & V8_MOD_V23HD)) start_v23(o, 1, 0);
            else if (o->v8.selected == 12 && (o->cfg.modes & V8_MOD_V21)) start_v21(o);
            else fail(o, ORIG_END_NO_COMMON);      /* a modulation not built yet */
            break;
        case V8O_RES_NO_TONE: fail(o, ORIG_END_NO_TONE); break;
        case V8O_RES_NO_JM: fail(o, ORIG_END_NO_JM); break;
        default: fail(o, ORIG_END_NO_COMMON); break;
        }
        break;

    case ORIG_LEGACY:
        tx = tick_legacy(o, rx);
        break;

    case ORIG_V22:
        tx = v22m_tick(&o->e.leg.v22, rx);
        v22_retrains(o);
        if (!o->connected) {
            if (o->e.leg.v22.tx_ready && o->e.leg.v22.rx_ready) {
                o->connected = 1; o->bitrate = o->e.leg.v22.bitrate;
                o->modulation = o->bitrate == 2400 ? ORIG_MOD_V22BIS : o->via_bell ? ORIG_MOD_BELL212A : ORIG_MOD_V22;
                o->cd_run = 0;
            } else if (o->via_bell && (o->cfg.modes & ORIG_MODE_BELL103) && o->e.leg.v22.state == V22S_TRAIN
                       && o->t > MS(B212_WAIT_MS)) {
                /* no 1200 bit/s answer to our scrambled ones: a Bell 103 answerer */
                o->b212_failed = 1;
                start_b103(o);
                tx = 0;
            } else if (o->t > MS(V22_TOTAL_MS) || o->e.leg.v22.state == V22S_FAILED) {
                fail(o, ORIG_END_NO_CARRIER);
            }
        } else {
            if (o->e.leg.v22.state == V22S_FAILED) fail(o, ORIG_END_LOST);     /* a retrain (6.4) that never completed */
            else if (o->e.leg.v22.rx.carrier) o->cd_run = 0;
            else if (++o->cd_run > MS(CD_LOSS_MS)) fail(o, ORIG_END_LOST);
        }
        break;

    case ORIG_V21:
        tx = tick_v21(o, rx);
        break;

    case ORIG_V23:
        tx = tick_v23(o, rx);
        break;

    case ORIG_V32:
        tx = v32_tick(&o->e.leg.v32, rx);
        if (o->e.leg.v32.retrains != o->rt_seen) ev_retrains_why(o, o->e.leg.v32.retrains, o->e.leg.v32.rt_why, o->ev.now);
        if (o->e.leg.v32.state == V32S_FAILED) { fail(o, v32_end(o)); tx = 0; break; }   /* carrier loss included */
        if (o->e.leg.v32.connected) {
            o->connected = 1; o->modulation = ORIG_MOD_V32BIS;
            o->bitrate = o->e.leg.v32.bitrate;          /* may change at a retrain */
        } else if (o->t > MS(V32_TOTAL_MS)) fail(o, ORIG_END_NO_CARRIER);
        break;

    case ORIG_V34:
        tx = v34orig_tick(&o->e.v34, rx);
        /* x2 offered: the first Phase 2 has heard the server's reversal
         * before its L1, and its INFO0a is an x2 server's */
        /* K56flex agreed: the first Phase 2's INFO1a flagged it */
        if (o->k56_res == V8R_RES_AGREED && o->e.v34.state == V34O_TRAINING && o->e.v34.connects == 0
            && o->e.v34.retrains == 0 && k56c_info1a_k56(o->e.v34.p2.info1a.freq_off)) {
            start_k56(o);
            tx = 0;
            break;
        }
        if ((o->cfg.modes & ORIG_MODE_X2) && o->k56_res != V8R_RES_AGREED && o->e.v34.state == V34O_PHASE2 && o->e.v34.retrains == 0
            && o->e.v34.p2.state == P2L_PROBE_RX
            && x2c_server_is_x2(&o->e.v34.p2.info0a, o->cfg.law == 2, o->cfg.opts)) {
            start_x2(o);
            break;
        }
        if (o->e.v34.retrains != o->rt_seen)
            /* ours: v34dx's in data mode or Phases 3 and 4 (its why), else
             * Phase 2's own or a first S that never came */
            ev_retrains(o, o->e.v34.retrains, o->e.v34.retrains_ours,
                        o->e.v34.state != V34O_TRAINING && o->e.v34.dx.state == DX_RETRAIN ? o->e.v34.dx.retrain_ours : WHY_OURS);
        if (o->e.v34.state == V34O_ENDED) { fail(o, v34_end(o)); tx = 0; break; }   /* carrier loss included */
        if (o->e.v34.state == V34O_DATA) {
            /* also after a rate renegotiation or a retrain */
            o->connected = 1; o->modulation = ORIG_MOD_V34;
            o->bitrate = v34orig_tx_rate(&o->e.v34); o->rx_bitrate = v34orig_rx_rate(&o->e.v34);
        } else if (!o->connected && o->t > MS(V34_TOTAL_MS)) fail(o, ORIG_END_NO_CARRIER);
        break;

    case ORIG_V90:
        tx = v90a_tick(&o->e.v90, rx);
        if (o->e.v90.retrains != o->rt_seen) ev_retrains(o, o->e.v90.retrains, o->e.v90.retrains_ours, o->e.v90.rt_why);
        if (o->e.v90.state == V90A_ENDED) { fail(o, v90_end(o)); tx = 0; break; }
        if (o->e.v90.state == V90A_DATA) {
            /* bitrate: what we send (V.34 or PCM upstream), rx_bitrate: the PCM downstream */
            o->connected = 1; o->modulation = o->e.v90.pcm ? ORIG_MOD_V92 : ORIG_MOD_V90;
            o->bitrate = v90a_tx_rate(&o->e.v90); o->rx_bitrate = v90a_rx_rate(&o->e.v90);
        } else if (!o->connected && o->t > MS(V90_TOTAL_MS)) fail(o, ORIG_END_NO_CARRIER);
        break;

    case ORIG_X2:
        tx = x2c_tick(&o->e.x2, rx);
        if (o->e.x2.retrains != o->rt_seen) ev_retrains(o, o->e.x2.retrains, o->e.x2.retrains_ours, WHY_OURS);
        if (o->e.x2.state == X2CL_ENDED) { fail(o, x2_end(o)); tx = 0; break; }
        if (o->e.x2.state == X2CL_DATA) {
            /* bitrate: what we send (V.34 upstream), rx_bitrate: the PCM downstream */
            o->connected = 1; o->modulation = ORIG_MOD_X2;
            o->bitrate = o->e.x2.up_bps; o->rx_bitrate = o->e.x2.down_bps;
        } else if (!o->connected && o->t > MS(X2_TOTAL_MS)) fail(o, ORIG_END_X2_FAILED);
        break;

    case ORIG_K56:
        tx = k56c_tick(&o->e.k56, rx);
        if (o->e.k56.state == K56CL_ENDED) { fail(o, o->connected ? ORIG_END_LOST : ORIG_END_K56_FAILED); tx = 0; break; }
        if (o->e.k56.state == K56CL_DATA) {
            /* bitrate: what we send (V.34 upstream), rx_bitrate: the PCM downstream */
            o->connected = 1; o->modulation = ORIG_MOD_K56;
            o->bitrate = o->e.k56.up_bps; o->rx_bitrate = o->e.k56.down_bps;
        } else if (!o->connected && o->t > MS(X2_TOTAL_MS)) fail(o, ORIG_END_K56_FAILED);
        break;

    case ORIG_BELL: {
        /* orig.h, 3.: silent; the Bell answer tone, or (Bell 103) a carrier
         * in its answer channel that is not the 2100 Hz tone */
        int carrier, tone = belltone_tick(&o->btone, rx), b212 = (o->cfg.modes & ORIG_MODE_BELL212A) && !o->b212_failed;
        (void)v21_rx(o, rx, &carrier);
        (void)tonedet_tick(&o->t2100, rx);
        if (carrier && o->t2100.blocks == 0) { if (o->bell_run < MS(60000)) o->bell_run++; }
        else o->bell_run = 0;
        if (tone && (b212 || (o->cfg.modes & ORIG_MODE_BELL103))) { bell_on_tone(o); break; }
        if ((o->cfg.modes & ORIG_MODE_BELL103) && o->bell_run >= MS(b212 ? BELL103_LATE_MS : BELL103_CD_MS)) {
            start_b103(o);
            break;
        }
        if (o->t > MS(BELL_WAIT_MS)) fail(o, ORIG_END_NO_CARRIER);
        break;
    }

    case ORIG_FAILED:
        break;
    }
    return tx;
}

int orig_moving(const orig_t *o)
{
    if (!o->connected) return 0;
    if (o->phase == ORIG_V22) return !o->e.leg.v22.retraining && o->e.leg.v22.tx_ready && o->e.leg.v22.rx_ready;
    if (o->phase == ORIG_V32) return !o->e.leg.v32.retraining && o->e.leg.v32.tx_ready && o->e.leg.v32.rx_ready;
    if (o->phase == ORIG_V34) return o->e.v34.state == V34O_DATA;
    if (o->phase == ORIG_V90) return o->e.v90.state == V90A_DATA;
    if (o->phase == ORIG_X2) return x2c_moving(&o->e.x2);
    if (o->phase == ORIG_K56) return k56c_moving(&o->e.k56);
    return 1;
}

void orig_line_fill(orig_t *o, int on)
{
    if (o->phase == ORIG_V90) v90arx_fill_host(&o->e.v90.rx, on);
}

int orig_line_slip(orig_t *o, int delta, int32_t rel)
{
    return o->phase == ORIG_V90 ? v90a_slip(&o->e.v90, delta, rel) : -1;
}

int orig_retraining(const orig_t *o)
{
    if (o->phase == ORIG_V22) return o->e.leg.v22.retraining != 0;
    if (o->phase == ORIG_V32) return o->e.leg.v32.retraining != 0;
    if (o->phase == ORIG_V34) return o->connected && o->e.v34.state != V34O_DATA && o->e.v34.state != V34O_RENEG;
    /* V.90, V.92: a renegotiation is not one */
    if (o->phase == ORIG_V90) return o->connected && o->e.v90.state != V90A_DATA && o->e.v90.state != V90A_RENEG;
    /* x2: a rate change is not one */
    if (o->phase == ORIG_X2) return o->connected && o->e.x2.state != X2CL_DATA && o->e.x2.state != X2CL_RENEG;
    return 0;
}

/* After the end the engine the call last ran is still in memory (nothing
 * starts another once the phase is ORIG_FAILED), and the modulation names
 * it: V.34 and V.90 / V.92 are only ever set by their own engines */
int orig_retrains(const orig_t *o)
{
    if (o->phase == ORIG_V22) return o->e.leg.v22.retrains;
    if (o->phase == ORIG_V32) return o->e.leg.v32.retrains;
    if (o->phase == ORIG_V34 || (o->phase == ORIG_FAILED && o->modulation == ORIG_MOD_V34)) return o->e.v34.retrains;
    if (o->phase == ORIG_V90 || (o->phase == ORIG_FAILED && (o->modulation == ORIG_MOD_V90 || o->modulation == ORIG_MOD_V92)))
        return o->e.v90.retrains;
    if (o->phase == ORIG_X2 || (o->phase == ORIG_FAILED && o->modulation == ORIG_MOD_X2)) return o->e.x2.retrains;
    return 0;
}

int orig_snr_db10(const orig_t *o)
{
    /* V.32bis: mean power of the points of each rate, signal space units
     * squared (v32/test/test_code) */
    static const int v32_pw[V32_NRATES] = { 40, 40, 40, 42, 41 };
    int v;
    if (!o->connected) return -1;
    if (o->phase == ORIG_V90) return v90a_snr_db10(&o->e.v90);     /* of the PCM downstream */
    if (o->phase == ORIG_V34) {
        /* as answer_snr_db10: |e|^2 / |d|^2 in Q16; in data mode only */
        if (o->e.v34.state != V34O_DATA) return -1;
        v = probe_db10(65536, o->e.v34.dx.up.rx.mse > 0 ? o->e.v34.dx.up.rx.mse : 1);
        return v < 0 ? 0 : v > 600 ? 600 : v;
    }
    if (o->phase == ORIG_V32) {
        if (o->e.leg.v32.rate < 0 || o->e.leg.v32.retraining) return -1;
        /* 4096 = one unit squared, as v32rx_t.mse */
        v = probe_db10((int64_t)v32_pw[o->e.leg.v32.rate] * 4096, o->e.leg.v32.rx.mse > 0 ? o->e.leg.v32.rx.mse : 1);
        return v < 0 ? 0 : v > 600 ? 600 : v;
    }
    if (o->phase != ORIG_V22) return -1;
    /* as answer_snr_db10: 4096 = one unit squared, the points have a mean
     * power of 10 */
    v = probe_db10(10 * 4096, o->e.leg.v22.rx.mse > 0 ? o->e.leg.v22.rx.mse : 1);
    return v < 0 ? 0 : v > 600 ? 600 : v;
}

int orig_reneg_cev(const orig_t *o)
{
    if (o->phase == ORIG_V34) {     /* the answerer's S heard (DX_RN_S), else ours: rate_down's */
        if (o->e.v34.dx.clearing) return CEV_NONE;   /* our cleardown is not a renegotiation */
        return v34dx_reneg_cev(&o->e.v34.dx);
    }
    if (o->phase == ORIG_V90) {     /* its Rd, ours asked for, ours for the line: down, or up again */
        if (o->e.v90.clearing) return CEV_NONE;
        return o->e.v90.reneg_ours == 0 ? CEV_FAR : o->e.v90.reneg_ours == 2 ? CEV_OF(WHY_RX_ERRORS) : CEV_OF(WHY_OURS);   /* 3: up */
    }
    if (o->phase == ORIG_V32)       /* the answerer's preamble heard, else ours (v32_t.rn_why) */
        return o->e.leg.v32.rn_why == V32_WHY_FAR ? CEV_FAR : CEV_OF(o->e.leg.v32.rn_why);
    return CEV_OF(WHY_OURS);
}

int orig_retrain(orig_t *o)
{
    if (o->phase == ORIG_V34) return o->connected ? v34orig_retrain(&o->e.v34) : -1;
    if (o->phase == ORIG_V90) return o->connected ? v90a_retrain(&o->e.v90) : -1;
    if (o->phase == ORIG_X2) return x2c_retrain(&o->e.x2);
    if (o->phase == ORIG_V32) return o->connected ? v32_retrain(&o->e.leg.v32) : -1;
    if (o->phase != ORIG_V22 || !o->connected || o->e.leg.v22.bitrate != 2400) return -1;
    v22m_retrain(&o->e.leg.v22);
    return 0;
}

int orig_rtd(const orig_t *o)
{
    /* (0: not measured, as answer_rtd: a retrain's Phase 2 not done) */
    if (o->phase == ORIG_V34) return o->connected && o->e.v34.p2.rtd > 0 ? o->e.v34.p2.rtd : -1;
    if (o->phase == ORIG_V90) return o->connected && o->e.v90.p2.rtd > 0 ? o->e.v90.p2.rtd : -1;     /* RTDEa */
    if (o->phase == ORIG_X2) return o->connected ? o->e.x2.cfg.rtd : -1;
    if (o->phase != ORIG_V32 || !o->connected || o->e.leg.v32.nt <= 0) return -1;
    return o->e.leg.v32.nt - 64 * 10 / 3;
}

int orig_renegotiate(orig_t *o, int max_rx_bps)
{
    if (o->phase == ORIG_V90) return o->connected ? v90a_renegotiate(&o->e.v90, max_rx_bps) : -1;
    if (o->phase == ORIG_X2) return x2c_renegotiate(&o->e.x2, max_rx_bps);
    if (o->phase == ORIG_V32) {
        /* (8.1) one rate both ways: up to the highest within max_rx_bps (0: none) */
        int k = V32_NRATES - 1;
        while (k > 0 && max_rx_bps > 0 && V32_BITRATE(k) > max_rx_bps) k--;
        return o->connected ? v32_renegotiate(&o->e.leg.v32, k) : -1;
    }
    return o->phase == ORIG_V34 && o->connected ? v34orig_renegotiate(&o->e.v34, max_rx_bps) : -1;
}

int orig_cleardown(orig_t *o)
{
    if (o->phase == ORIG_V90) return o->connected ? v90a_cleardown(&o->e.v90) : -1;
    return o->phase == ORIG_V34 && o->connected ? v34orig_cleardown(&o->e.v34) : -1;
}


int orig_mp_snr_db10(const orig_t *o)
{
    int v = o->phase == ORIG_V34 ? (int)o->e.v34.dx.snr_db10 : 0;
    return v <= 0 ? -1 : v > 600 ? 600 : v;
}

int orig_v34_echo(const orig_t *o, v34dx_echo_t *e)
{
    if (o->phase != ORIG_V34 || (o->e.v34.state != V34O_DATA && o->e.v34.state != V34O_RENEG)) return -1;
    v34dx_echo(&o->e.v34.dx, e);
    return 0;
}
