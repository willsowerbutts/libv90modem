/* libv90modem: the start-up diagnostics (v90m_get_diag, v90m_err_name;
 * api/v90modem_diag.h). Reads the modem, never changes it: the phase and
 * the modulation chosen after each sample, the cause of the end from the
 * engine that ran last, the deepest that has a number. */
#pragma GCC visibility push(default)
#include "../include/v90modem.h"
#pragma GCC visibility pop
#include "v90modem_diag.h"
#include <string.h>
#include "../modem/probe.h"
#include "../modem/clock.h"

#define C(fam, n) V90M_DIAG_CODE(fam, n)

/* ------------------------------------------------------------ the names */
#define N(e) [e] = #e
static const char *const v8_names[] = { N(V8_ERR_NO_TONE), N(V8_ERR_NO_JM), N(V8_ERR_NO_COMMON), N(V8_ERR_NO_CM) };
static const char *const v21_names[] = { N(V21_ERR_NO_CARRIER), N(V21_ERR_CARRIER) };
static const char *const v22_names[] = { N(V22_ERR_NO_ANSWER), N(V22_ERR_HANDSHAKE), N(V22_ERR_RETRAIN), N(V22_ERR_CARRIER) };
static const char *const v32_names[] = { N(V32_ERR_NO_TONE), N(V32_ERR_TRAIN), N(V32_ERR_NO_RATE), N(V32_ERR_CARRIER) };
static const char *const p2d_names[] = {
    N(P2D_ERR_INFO0), N(P2D_ERR_REV), N(P2D_ERR_TONE_A), N(P2D_ERR_INFO1A), N(P2D_ERR_PCM_UP), N(P2D_ERR_TIME)
};
static const char *const p34_names[] = {
    N(P34_ERR_NO_S), N(P34_ERR_JA), N(P34_ERR_UINFO), N(P34_ERR_NO_S2), N(P34_ERR_DIL_END), N(P34_ERR_CPT),
    N(P34_ERR_CP), N(P34_ERR_RATE), N(P34_ERR_B1), N(P34_ERR_CLEARDOWN), N(P34_ERR_CARRIER), N(P34_ERR_HANGUP)
};
static const char *const v92d_names[] = {
    N(V92D_ERR_NO_RU), N(V92D_ERR_JA), N(V92D_ERR_UINFO), N(V92D_ERR_NO_SU), N(V92D_ERR_CPT), N(V92D_ERR_DESIGN),
    N(V92D_ERR_CPU), N(V92D_ERR_B1), N(V92D_ERR_CLEARDOWN), N(V92D_ERR_HANGUP), N(V92D_ERR_CARRIER)
};
static const char *const p2n_names[] = {
    N(P2N_ERR_INFO0), N(P2N_ERR_REV), N(P2N_ERR_INFO1C), N(P2N_ERR_NO_RATE), N(P2N_ERR_TIME)
};
static const char *const dx_names[] = {
    N(DX_ERR_CFG), N(DX_ERR_NO_S), N(DX_ERR_RATE), N(DX_ERR_B1), N(DX_ERR_CLEARDOWN), N(DX_ERR_CARRIER), N(DX_ERR_HANGUP)
};
static const char *const v34a_names[] = {
    N(V34A_ERR_PHASE2), N(V34A_ERR_TRAINING), N(V34A_ERR_RETRAINS), N(V34A_ERR_CLEARDOWN), N(V34A_ERR_CARRIER),
    N(V34A_ERR_HANGUP)
};
static const char *const x2d_names[] = {
    N(X2D_ERR_CFG), N(X2D_ERR_NO_J), N(X2D_ERR_NO_S4), N(X2D_ERR_NO_MP), N(X2D_ERR_RATE), N(X2D_ERR_PAD),
    N(X2D_ERR_UP), N(X2D_ERR_NO_E), N(X2D_ERR_B1), N(X2D_ERR_CARRIER), N(X2D_ERR_RENEG), N(X2D_ERR_HANGUP),
    N(X2D_ERR_RETRAIN), N(X2D_ERR_RETRAINS)
};
static const char *const k56d_names[] = {
    N(K56D_ERR_CFG), N(K56D_ERR_NO_S), N(K56D_ERR_NO_J), N(K56D_ERR_J), N(K56D_ERR_NO_MP), N(K56D_ERR_RATE),
    N(K56D_ERR_NO_E), N(K56D_ERR_B1), N(K56D_ERR_CARRIER), N(K56D_ERR_RENEG), N(K56D_ERR_CLEARDOWN),
    N(K56D_ERR_HANGUP), N(K56D_ERR_LAW), N(K56D_ERR_FRAMES), N(K56D_ERR_DEAF)
};
static const char *const p2l_names[] = { N(P2L_ERR_INFO0), N(P2L_ERR_REV), N(P2L_ERR_INFO1A), N(P2L_ERR_NO_RATE) };
static const char *const v34o_names[] = {
    N(V34O_ERR_PHASE2), N(V34O_ERR_TRAINING), N(V34O_ERR_RETRAINS), N(V34O_ERR_CLEARDOWN), N(V34O_ERR_CARRIER),
    N(V34O_ERR_HANGUP)
};
static const char *const v90a_names[] = {
    N(V90A_ERR_PHASE2), N(V90A_ERR_SD), N(V90A_ERR_TRAIN), N(V90A_ERR_JD), N(V90A_ERR_JDP), N(V90A_ERR_DIL),
    N(V90A_ERR_RI), N(V90A_ERR_PHASE4), N(V90A_ERR_B1D), N(V90A_ERR_RATE), N(V90A_ERR_CLEARDOWN),
    N(V90A_ERR_HANGUP), N(V90A_ERR_CARRIER), N(V90A_ERR_JP), N(V90A_ERR_CPD), N(V90A_ERR_RETRAINS)
};
static const char *const ans_names[] = {
    N(ANS_ERR_TIMEOUT), N(ANS_ERR_RETRAINS), N(ANS_ERR_START), N(ANS_ERR_K56_RETRAIN), N(ANS_ERR_HST_LINK),
    N(ANS_ERR_HST_CARRIER)
};
static const char *const orig_names[] = { N(ORIG_ERR_TIMEOUT) };
static const char *const x2c_names[] = {
    N(X2C_ERR_NO_SCRIPT), N(X2C_ERR_NO_RECORD), N(X2C_ERR_RATE), N(X2C_ERR_NO_START),
    N(X2C_ERR_RENEG), N(X2C_ERR_RETRAIN), N(X2C_ERR_RETRAINS)
};
static const char *const k56c_names[] = {
    N(K56C_ERR_TRAIN), N(K56C_ERR_R2), N(K56C_ERR_MARK), N(K56C_ERR_MP), N(K56C_ERR_E), N(K56C_ERR_B1),
    N(K56C_ERR_CARRIER)
};
#undef N

#define FAM(t) { t, sizeof t / sizeof t[0] }
static const struct { const char *const *name; unsigned n; } fam[DG_NFAM] = {
    [DG_V8] = FAM(v8_names),       [DG_V21] = FAM(v21_names),
    [DG_V22] = FAM(v22_names),    [DG_V32] = FAM(v32_names),
    [DG_P2D] = FAM(p2d_names),    [DG_P34] = FAM(p34_names),
    [DG_V92D] = FAM(v92d_names), [DG_P2N] = FAM(p2n_names),
    [DG_DX] = FAM(dx_names),       [DG_V34A] = FAM(v34a_names),
    [DG_X2D] = FAM(x2d_names),    [DG_K56D] = FAM(k56d_names),
    [DG_P2L] = FAM(p2l_names),    [DG_V34O] = FAM(v34o_names),
    [DG_V90A] = FAM(v90a_names), [DG_ANS] = FAM(ans_names),
    [DG_ORIG] = FAM(orig_names),   [DG_X2C] = FAM(x2c_names),
    [DG_K56C] = FAM(k56c_names)
};
#undef FAM
/* each table runs from 1 to its family's count (index 0 unused): one
 * typedef per family, so that a count and its table cannot drift apart */
#define ROWS(t, count) typedef char dg_rows_##t[sizeof t / sizeof t[0] == (count) + 1 ? 1 : -1];
ROWS(v8_names, DG_COUNT_V8) ROWS(v21_names, DG_COUNT_V21) ROWS(v22_names, DG_COUNT_V22)
ROWS(v32_names, DG_COUNT_V32) ROWS(p2d_names, DG_COUNT_P2D) ROWS(p34_names, DG_COUNT_P34)
ROWS(v92d_names, DG_COUNT_V92D) ROWS(p2n_names, DG_COUNT_P2N) ROWS(dx_names, DG_COUNT_DX)
ROWS(v34a_names, DG_COUNT_V34A) ROWS(x2d_names, DG_COUNT_X2D) ROWS(k56d_names, DG_COUNT_K56D)
ROWS(p2l_names, DG_COUNT_P2L) ROWS(v34o_names, DG_COUNT_V34O) ROWS(v90a_names, DG_COUNT_V90A)
ROWS(ans_names, DG_COUNT_ANS) ROWS(orig_names, DG_COUNT_ORIG) ROWS(x2c_names, DG_COUNT_X2C)
ROWS(k56c_names, DG_COUNT_K56C)
#undef ROWS
/* a family's numbers stay below the next family's base */
typedef char dg_fits[DG_COUNT_V8 < 100 && DG_COUNT_V21 < 100 && DG_COUNT_V22 < 100 && DG_COUNT_V32 < 100
                     && DG_COUNT_P2D < 100 && DG_COUNT_P34 < 100 && DG_COUNT_V92D < 100 && DG_COUNT_P2N < 100
                     && DG_COUNT_DX < 100 && DG_COUNT_V34A < 100 && DG_COUNT_X2D < 100 && DG_COUNT_K56D < 100
                     && DG_COUNT_P2L < 100 && DG_COUNT_V34O < 100 && DG_COUNT_V90A < 100 && DG_COUNT_ANS < 100
                     && DG_COUNT_ORIG < 100 ? 1 : -1];

const char *v90m_err_name(int code)
{
    int f, n;
    if (code == 0) return "none";
    if (code < 0) return "?";
    f = code / 100; n = code % 100;
    if (f >= DG_NFAM || n == 0 || (unsigned)n >= fam[f].n || !fam[f].name[n]) return "?";
    return fam[f].name[n];
}

static const char *const phase_names[] = { "none", "tone", "v8", "phase2", "phase3", "phase4", "train", "data" };
static const char *const conn_names[] = { "none", "V.21", "V.22", "V.22bis", "V.90", "V.34", "V.32bis", "V.92",
                                          "Bell 103", "Bell 212A", "x2", "K56flex", "HST", "V.23" };
/* one name per value of each enum: a table's size is its enum's last value + 1 */
typedef char dg_phase_rows[sizeof phase_names / sizeof phase_names[0] == (unsigned)DG_LAST_PHASE + 1 ? 1 : -1];
typedef char dg_conn_rows[sizeof conn_names / sizeof conn_names[0] == (unsigned)DG_LAST_CONN + 1 ? 1 : -1];

const char *v90m_phase_name(v90m_phase p)
{
    return (unsigned)p < sizeof phase_names / sizeof phase_names[0] ? phase_names[p] : "?";
}

const char *v90m_conn_name(v90m_conn c)
{
    return (unsigned)c < sizeof conn_names / sizeof conn_names[0] ? conn_names[c] : "?";
}

static const char *const stop_names[] = { "none", "signal", "b1", "rate", "cleardown_far", "cleardown_ours", "retrains",
                                          "retrain_failed", "other" };
static const char *const stage_names[] = { "none", "data", "reneg_s", "reneg_train", "reneg_mp", "reneg_b1", "retrain" };
typedef char dg_stop_rows[sizeof stop_names / sizeof stop_names[0] == (unsigned)DG_LAST_STOP + 1 ? 1 : -1];
typedef char dg_stage_rows[sizeof stage_names / sizeof stage_names[0] == (unsigned)DG_LAST_STAGE + 1 ? 1 : -1];

const char *v90m_stop_name(v90m_stop s)
{
    return (unsigned)s < sizeof stop_names / sizeof stop_names[0] ? stop_names[s] : "?";
}

const char *v90m_stage_name(v90m_stage s)
{
    return (unsigned)s < sizeof stage_names / sizeof stage_names[0] ? stage_names[s] : "?";
}

static const char *const cause_names[] = { "none", "far", "ours", "rx_errors", "rx_lost", "host", "rx_frames",
                                            "b1", "rate_up" };
typedef char dg_cause_rows[sizeof cause_names / sizeof cause_names[0] == (unsigned)DG_LAST_CAUSE + 1 ? 1 : -1];

const char *v90m_cause_name(v90m_cause c)
{
    return (unsigned)c < sizeof cause_names / sizeof cause_names[0] ? cause_names[c] : "?";
}

const char *v90m_basis_name(v90m_basis b)
{
    static const char *const names[] = { "none", "trying", "heard", "v8", "qc" };
    typedef char rows[sizeof names / sizeof names[0] == (unsigned)V90M_BASIS_QC + 1 ? 1 : -1];
    (void)sizeof(rows);
    return (unsigned)b < sizeof names / sizeof names[0] ? names[b] : "?";
}

/* ------------------------------------------- the phase and the choice */
/* V.8's choice (JM), as the modems go on with it (answer.c tick_v8,
 * orig.c ORIG_V8): V90M_CONN_NONE where nothing follows. The V.22 item is
 * V.22 and V.22bis: V.22bis until the connection says which. */
static uint8_t v8_choice(int sel, unsigned modes)
{
    if (sel == V8_SEL_V90) return (modes & ANS_MODE_V90) ? V90M_CONN_V90 : V90M_CONN_NONE;
    switch (sel) {
    case 1:  return (modes & V8_MOD_V34) ? V90M_CONN_V34 : V90M_CONN_NONE;
    case 3:  return (modes & V8_MOD_V32) ? V90M_CONN_V32BIS : V90M_CONN_NONE;
    case 4:  return (modes & V8_MOD_V22) ? V90M_CONN_V22BIS : V90M_CONN_NONE;
    case 10: return (modes & V8_MOD_V23) ? V90M_CONN_V23 : V90M_CONN_NONE;
    case 11: return (modes & V8_MOD_V23HD) ? V90M_CONN_V23 : V90M_CONN_NONE;
    case 12: return (modes & V8_MOD_V21) ? V90M_CONN_V21 : V90M_CONN_NONE;
    default: return V90M_CONN_NONE;
    }
}

/* V.34's Phases 3 and 4 and data mode, either role */
static uint8_t dx_phase(const v34dx_t *dx)
{
    if (dx->state <= DX_P3_RX) return V90M_PHASE_PHASE3;
    return dx->state <= DX_P4_E ? V90M_PHASE_PHASE4 : V90M_PHASE_DATA;
}
static uint8_t legacy_phase(int connected) { return connected ? V90M_PHASE_DATA : V90M_PHASE_TRAIN; }

/* the x2 client (modem/x2c.h): its marker ends Phase 2; its MP, Phase 4 */
static uint8_t x2c_phase(const x2c_t *c)
{
    switch (c->state) {
    case X2CL_MARK_WAIT: case X2CL_MARKER: case X2CL_RT: return V90M_PHASE_PHASE2;
    case X2CL_P3: case X2CL_QUIET: return V90M_PHASE_PHASE3;
    case X2CL_P4: case X2CL_MP: case X2CL_START: return V90M_PHASE_PHASE4;
    default: return V90M_PHASE_DATA;
    }
}

/* V.92 Quick Connect taken and not given up for V.8 */
static int qc_taken(const answer_t *a)
{
    return (a->v8.qc.flags & (V8A_QC_ACCEPTED | V8A_QC_FALLBACK)) == V8A_QC_ACCEPTED;
}

/* the modulation the answering modem's start-up is on, and why; sel: the
 * one chosen, as diag_track_answer has it */
void neg_track_answer(neg_track_t *t, const answer_t *a, uint8_t sel)
{
    uint8_t on = t->trying, why = t->basis;
    uint8_t got = !a->used_v8 ? V90M_BASIS_HEARD : qc_taken(a) ? V90M_BASIS_QC : V90M_BASIS_V8;
    switch (a->phase) {
    case ANS_V8: case ANS_V8BIS:
        on = a->phase == ANS_V8 && a->v8.selected ? v8_choice(a->v8.selected, a->cfg.modes) : V90M_CONN_NONE;
        why = on != V90M_CONN_NONE ? V90M_BASIS_V8 : V90M_BASIS_NONE;
        break;
    case ANS_V22:
        on = a->connected ? (uint8_t)a->modulation : a->via_bell || answer_bell_tone(a) ? V90M_CONN_BELL212A : V90M_CONN_V22BIS;
        why = !a->used_v8 && !a->connected && !a->via_bell && a->v22.state == V22S_WAIT ? V90M_BASIS_TRYING : got;
        break;
    case ANS_V21:
        on = (uint8_t)a->fsk_mod;
        why = !a->used_v8 && !a->connected && a->fsk_mod == ANS_MOD_V21 && !answer_v21_mark(a) ? V90M_BASIS_TRYING : got;
        break;
    case ANS_V23:
        /* a caller without V.8: our offer until it has been heard (its
         * carrier held, or half duplex its first character) */
        on = V90M_CONN_V23;
        why = !a->used_v8 && !a->connected ? V90M_BASIS_TRYING : got;
        break;
    case ANS_HST_WAIT:
        on = V90M_CONN_HST; why = V90M_BASIS_TRYING;
        break;
    case ANS_FAILED:
        break;
    default:
        /* x2 and K56flex: the client's own signals chose them, not the JM */
        on = sel;
        why = sel == V90M_CONN_NONE ? V90M_BASIS_NONE
            : sel == V90M_CONN_X2 || sel == V90M_CONN_K56FLEX ? V90M_BASIS_HEARD : got;
        break;
    }
    t->trying = on; t->basis = why;
    t->flags = (uint8_t)((a->v8.njm > 0 ? DG_NEG_MENU : 0) | (a->used_v8 ? DG_NEG_V8 : 0));
}

void neg_track_orig(neg_track_t *t, const orig_t *o, uint8_t sel)
{
    uint8_t on = t->trying, why = t->basis;
    switch (o->phase) {
    case ORIG_V8:
        on = o->v8.selected ? v8_choice(o->v8.selected, o->cfg.modes) : V90M_CONN_NONE;
        why = on != V90M_CONN_NONE ? V90M_BASIS_V8 : V90M_BASIS_NONE;
        break;
    case ORIG_V23:
        /* after V.8, its JM; after ANS, the answerer's mark heard, or half
         * duplex our start on its silence until it has been heard */
        on = V90M_CONN_V23;
        why = o->used_v8 ? V90M_BASIS_V8
            : o->e.v23.cfg.plan == V23_HALF && !o->connected ? V90M_BASIS_TRYING : V90M_BASIS_HEARD;
        break;
    case ORIG_LEGACY: case ORIG_BELL:
        on = V90M_CONN_NONE; why = V90M_BASIS_NONE;
        break;
    case ORIG_FAILED:
        break;
    default:
        on = sel; why = sel == V90M_CONN_NONE ? V90M_BASIS_NONE : o->used_v8 ? V90M_BASIS_V8 : V90M_BASIS_HEARD;
        break;
    }
    t->trying = on; t->basis = why;
    t->flags = (uint8_t)((o->v8.jm_seen ? DG_NEG_MENU : 0) | (o->used_v8 ? DG_NEG_V8 : 0));
}

void diag_track_answer(diag_track_t *t, const answer_t *a)
{
    uint8_t ph = t->phase, sel = t->sel;
    switch (a->phase) {
    case ANS_V8:
        ph = a->v8.state <= V8A_ANSAM ? V90M_PHASE_TONE : V90M_PHASE_V8;
        if (a->v8.selected) sel = v8_choice(a->v8.selected, a->cfg.modes);
        break;
    case ANS_V8BIS:
        ph = V90M_PHASE_TONE;
        break;
    case ANS_V22:
        /* a caller without V.8: chosen once it is heard (its signal, or
         * its reply to the Bell answer tone) */
        ph = legacy_phase(a->connected);
        if (a->connected) sel = (uint8_t)a->modulation;
        else if (a->via_bell) sel = V90M_CONN_BELL212A;
        else if (a->used_v8 || a->v22.state != V22S_WAIT) sel = V90M_CONN_V22BIS;
        break;
    case ANS_V21:
        /* V.21 after a silent V.22 wait is a guess; Bell 103 is heard */
        ph = legacy_phase(a->connected);
        if (a->connected || a->used_v8 || a->fsk_mod == ANS_MOD_BELL103) sel = (uint8_t)a->fsk_mod;
        break;
    case ANS_V23:
        ph = legacy_phase(a->connected); sel = V90M_CONN_V23;
        break;
    case ANS_V32_SIL: case ANS_V32:
        ph = legacy_phase(a->connected); sel = V90M_CONN_V32BIS;
        break;
    case ANS_P2: case ANS_RETRAIN:
        ph = V90M_PHASE_PHASE2;
        if (sel != V90M_CONN_V90 && sel != V90M_CONN_V92) sel = V90M_CONN_V90;
        break;
    case ANS_P3:
        ph = a->p34.state < P34_RI ? V90M_PHASE_PHASE3 : V90M_PHASE_PHASE4; sel = V90M_CONN_V90;
        break;
    case ANS_V90:
        ph = V90M_PHASE_DATA; sel = V90M_CONN_V90;
        break;
    case ANS_P3X:
        ph = a->u.v92.state < V92D_PH4 ? V90M_PHASE_PHASE3 : V90M_PHASE_PHASE4; sel = V90M_CONN_V92;
        break;
    case ANS_V92:
        ph = V90M_PHASE_DATA; sel = V90M_CONN_V92;
        break;
    case ANS_V34:
        if (a->v34.state == V34A_TRAINING) ph = dx_phase(&a->v34.dx);
        else if (a->v34.state == V34A_DATA || a->v34.state == V34A_RENEG) ph = V90M_PHASE_DATA;
        else ph = V90M_PHASE_PHASE2;
        sel = V90M_CONN_V34;
        break;
    case ANS_X2:
        ph = a->u.x2.state == X2D_RT ? V90M_PHASE_PHASE2 : a->u.x2.state == X2D_WAIT_J ? V90M_PHASE_PHASE3
           : a->u.x2.state < X2D_DATA ? V90M_PHASE_PHASE4 : V90M_PHASE_DATA;
        sel = V90M_CONN_X2;
        break;
    case ANS_K56:
        ph = a->u.k56.state <= K56D_WAIT_J ? V90M_PHASE_PHASE3 : a->u.k56.state < K56D_DATA ? V90M_PHASE_PHASE4
           : a->u.k56.state == K56D_RETRAIN ? V90M_PHASE_PHASE2 : V90M_PHASE_DATA;
        sel = V90M_CONN_K56FLEX;
        break;
    case ANS_K56RT:
        ph = V90M_PHASE_PHASE2; sel = V90M_CONN_K56FLEX;
        break;
    case ANS_HST_WAIT:
        ph = V90M_PHASE_TONE;           /* the silence after our answer tone */
        break;
    case ANS_HST:
        ph = legacy_phase(a->connected); sel = V90M_CONN_HST;
        break;
    case ANS_QC:            /* V.92 short Phase 1: V.8's place, V.92 (V.90's PCM) chosen */
        ph = V90M_PHASE_V8; sel = v8_choice(V8_SEL_V90, a->cfg.modes);
        break;
    default:
        break;
    }
    t->iphase = (uint8_t)a->phase; t->sel = sel;
    if (ph > t->phase) t->phase = ph;           /* the furthest reached */
}

void diag_track_orig(diag_track_t *t, const orig_t *o)
{
    uint8_t ph = t->phase, sel = t->sel;
    switch (o->phase) {
    case ORIG_V8:
        ph = o->v8.state == V8O_LISTEN ? V90M_PHASE_TONE : V90M_PHASE_V8;
        if (o->v8.selected) sel = v8_choice(o->v8.selected, o->cfg.modes);
        break;
    case ORIG_LEGACY: case ORIG_BELL:
        ph = V90M_PHASE_TRAIN;
        break;
    case ORIG_V22:
        ph = legacy_phase(o->connected);
        sel = o->connected ? (uint8_t)o->modulation : o->via_bell ? V90M_CONN_BELL212A : V90M_CONN_V22BIS;
        break;
    case ORIG_V21:
        ph = legacy_phase(o->connected); sel = (uint8_t)o->fsk_mod;
        break;
    case ORIG_V23:
        ph = legacy_phase(o->connected); sel = V90M_CONN_V23;
        break;
    case ORIG_V32:
        ph = legacy_phase(o->connected); sel = V90M_CONN_V32BIS;
        break;
    case ORIG_V34:
        if (o->e.v34.state == V34O_TRAINING) ph = dx_phase(&o->e.v34.dx);
        else if (o->e.v34.state == V34O_DATA || o->e.v34.state == V34O_RENEG) ph = V90M_PHASE_DATA;
        else ph = V90M_PHASE_PHASE2;
        sel = V90M_CONN_V34;
        break;
    case ORIG_V90:
        switch (o->e.v90.state) {
        case V90A_P3: ph = V90M_PHASE_PHASE3; break;
        case V90A_P4: ph = V90M_PHASE_PHASE4; break;
        case V90A_DATA: case V90A_RENEG: ph = V90M_PHASE_DATA; break;
        default: ph = V90M_PHASE_PHASE2; break;
        }
        sel = o->e.v90.pcm ? V90M_CONN_V92 : V90M_CONN_V90;
        break;
    case ORIG_X2:
        ph = x2c_phase(&o->e.x2);
        sel = V90M_CONN_X2;
        break;
    case ORIG_K56:
        /* the server's training to our MP, then Phase 4 (modem/k56c.h) */
        ph = o->e.k56.state == K56CL_DATA ? V90M_PHASE_DATA : k56c_in_phase4(&o->e.k56) ? V90M_PHASE_PHASE4 : V90M_PHASE_PHASE3;
        sel = V90M_CONN_K56FLEX;
        break;
    default:
        break;
    }
    t->iphase = (uint8_t)o->phase; t->sel = sel;
    if (ph > t->phase) t->phase = ph;           /* the furthest reached */
}

/* ------------------------------------------------------ why it ended */
static int v22_err(int lost, int engine_failed)
{
    if (lost) return C(DG_V22, engine_failed ? V22_ERR_RETRAIN : V22_ERR_CARRIER);
    return C(DG_V22, engine_failed ? V22_ERR_HANDSHAKE : V22_ERR_NO_ANSWER);
}

/* V.34 answering: Phase 2's or Phases 3 and 4's own cause where there is one */
static int v34a_err(const v34ans_t *v)
{
    if (v->error == V34A_ERR_PHASE2 && v->p2.error) return C(DG_P2N, v->p2.error);
    if (v->error == V34A_ERR_TRAINING && v->dx.error) return C(DG_DX, v->dx.error);
    return v->error ? C(DG_V34A, v->error) : 0;
}

/* K56flex did not start after our flagged INFO1a (ans_start_k56): the
 * engine is read only when it was started (a symbol rate of 3200) */
static int k56_start_err(const answer_t *a)
{
    if (a->v34.p2.sym_rate == 3200 && a->u.k56.error) return C(DG_K56D, a->u.k56.error);
    return C(DG_ANS, ANS_ERR_START);
}

/* Phase 2 ended and the next engine did not start (ans_v90.c: start_p34,
 * start_v92, start_v34_call): its own cause where it gave one. V.92's
 * engine shares its storage, and is not read. */
static int after_p2_err(const answer_t *a)
{
    int e;
    if (a->p2.mode == P2D_MODE_V92) return C(DG_ANS, ANS_ERR_START);
    if (a->p2.info1a.v90) return a->p34.error ? C(DG_P34, a->p34.error) : C(DG_ANS, ANS_ERR_START);
    e = v34a_err(&a->v34);
    return e ? e : C(DG_ANS, ANS_ERR_START);
}

int diag_err_answer(const answer_t *a, const diag_track_t *t)
{
    int e;
    if (a->phase != ANS_FAILED) return 0;
    switch (t->iphase) {
    case ANS_V8:
        return C(DG_V8, a->end == ANS_END_NO_COMMON ? V8_ERR_NO_COMMON : V8_ERR_NO_CM);
    case ANS_V22:
        return v22_err(a->end == ANS_END_LOST, a->v22.state == V22S_FAILED);
    case ANS_V21: case ANS_V23:
        return C(DG_V21, a->end == ANS_END_LOST ? V21_ERR_CARRIER : V21_ERR_NO_CARRIER);
    case ANS_V32:
        if (a->u.v32.error) return C(DG_V32, a->u.v32.error);
        break;
    case ANS_P2: case ANS_RETRAIN:
        if (a->p2.error) return C(DG_P2D, a->p2.error);
        if (a->p2.state == P2D_DONE) return after_p2_err(a);
        break;
    case ANS_P3: case ANS_V90:
        if (a->p34.error) return C(DG_P34, a->p34.error);
        if (a->p34.state == P34_RETRAIN) return C(DG_ANS, ANS_ERR_RETRAINS);
        break;
    case ANS_P3X: case ANS_V92:
        if (a->u.v92.error) return C(DG_V92D, a->u.v92.error);
        if (a->u.v92.state == V92D_RETRAIN) return C(DG_ANS, ANS_ERR_RETRAINS);
        break;
    case ANS_V34:
        if (a->v34.state == V34A_X2) return a->u.x2.error ? C(DG_X2D, a->u.x2.error) : C(DG_ANS, ANS_ERR_START);
        if (a->v34.state == V34A_K56) return k56_start_err(a);
        if ((e = v34a_err(&a->v34)) != 0) return e;
        if (a->v34.state == V34A_RETRAIN) return C(DG_ANS, ANS_ERR_RETRAINS);
        break;
    case ANS_X2:
        if (a->u.x2.error) return C(DG_X2D, a->u.x2.error);
        break;
    case ANS_K56:
        if (a->u.k56.error) return C(DG_K56D, a->u.k56.error);
        if (a->u.k56.state == K56D_RETRAIN) return C(DG_ANS, ANS_ERR_RETRAINS);
        break;
    case ANS_HST:
        /* HST (modem/ans_hst.c): no MNP link, the far carrier gone, the
         * retrains at the lowest rate failed */
        if (a->end == ANS_END_HST_FAILED) return C(DG_ANS, ANS_ERR_HST_LINK);
        if (a->end == ANS_END_LOST) return C(DG_ANS, ANS_ERR_HST_CARRIER);
        if (a->end == ANS_END_RETRAIN_FAILED) return C(DG_ANS, ANS_ERR_RETRAINS);
        break;
    case ANS_K56RT:
        if (a->v34.p2.state == P2N_K56) return k56_start_err(a);
        if (a->v34.p2.error) return C(DG_P2N, a->v34.p2.error);
        if (a->v34.p2.state == P2N_DONE || a->v34.p2.state == P2N_X2) return C(DG_ANS, ANS_ERR_K56_RETRAIN);
        break;
    default:
        break;
    }
    /* no engine's cause: the phase ran past the modem's own limit for it */
    return C(DG_ANS, ANS_ERR_TIMEOUT);
}

int diag_err_orig(const orig_t *o, const diag_track_t *t)
{
    if (o->phase != ORIG_FAILED) return 0;
    switch (t->iphase) {
    case ORIG_V8:
        return C(DG_V8, o->end == ORIG_END_NO_TONE ? V8_ERR_NO_TONE : o->end == ORIG_END_NO_JM ? V8_ERR_NO_JM : V8_ERR_NO_COMMON);
    case ORIG_V22:
        return v22_err(o->end == ORIG_END_LOST, o->e.leg.v22.state == V22S_FAILED);
    case ORIG_V21: case ORIG_V23:
        return C(DG_V21, o->end == ORIG_END_LOST ? V21_ERR_CARRIER : V21_ERR_NO_CARRIER);
    case ORIG_V32:
        if (o->e.leg.v32.error) return C(DG_V32, o->e.leg.v32.error);
        break;
    case ORIG_V34: {
        const v34orig_t *v = &o->e.v34;
        if (v->error == V34O_ERR_PHASE2 && v->p2.error) return C(DG_P2L, v->p2.error);
        if (v->error == V34O_ERR_TRAINING && v->dx.error) return C(DG_DX, v->dx.error);
        if (v->error) return C(DG_V34O, v->error);
        break;
    }
    case ORIG_V90:
        if (o->e.v90.error == V90A_ERR_PHASE2 && o->e.v90.p2.error) return C(DG_P2L, o->e.v90.p2.error);
        if (o->e.v90.error) return C(DG_V90A, o->e.v90.error);
        break;
    case ORIG_X2:
        if (o->e.x2.error) return C(DG_X2C, o->e.x2.error);
        break;
    case ORIG_K56:
        if (o->e.k56.error) return C(DG_K56C, o->e.k56.error);
        break;
    default:
        break;
    }
    /* the start-up ran past the calling modem's own limit for its phase
     * (ANS heard and no modulation, Bell, V.32bis, V.34, V.90) */
    return C(DG_ORIG, ORIG_ERR_TIMEOUT);
}

/* ------------------------------------- how a call ended after data mode */
void diag_data_end_none(v90m_data_end *e)
{
    memset(e, 0, sizeof *e);
    e->check = V90M_STOP_NONE; e->stage = V90M_STAGE_NONE; e->retrain_phase = V90M_PHASE_NONE;
    e->reneg_far = e->reneg_ms = e->snr_db10 = -1;
}

/* the check, from the end and the engines' cause (v90m_get_diag's) */
static v90m_stop stop_of(v90m_end end, int code)
{
    if (end == V90M_END_CLEARDOWN_FAR) return V90M_STOP_CLEARDOWN_FAR;
    if (end == V90M_END_CLEARDOWN_OURS) return V90M_STOP_CLEARDOWN_OURS;
    if (end == V90M_END_RETRAIN_FAILED)
        return code == C(DG_ANS, ANS_ERR_RETRAINS) || code == C(DG_V34A, V34A_ERR_RETRAINS) || code == C(DG_V34O, V34O_ERR_RETRAINS)
               || code == C(DG_X2D, X2D_ERR_RETRAINS) || code == C(DG_X2C, X2C_ERR_RETRAINS)
               ? V90M_STOP_RETRAINS : V90M_STOP_RETRAIN_FAILED;
    if (code == C(DG_DX, DX_ERR_CARRIER) || code == C(DG_P34, P34_ERR_CARRIER) || code == C(DG_V34A, V34A_ERR_CARRIER)
        || code == C(DG_V34O, V34O_ERR_CARRIER))
        return V90M_STOP_SIGNAL;
    if (code == C(DG_DX, DX_ERR_B1) || code == C(DG_P34, P34_ERR_B1)) return V90M_STOP_B1;
    if (code == C(DG_DX, DX_ERR_RATE) || code == C(DG_P34, P34_ERR_RATE)) return V90M_STOP_RATE;
    if (code == C(DG_X2D, X2D_ERR_CARRIER)) return V90M_STOP_SIGNAL;
    if (code == C(DG_X2D, X2D_ERR_RATE)) return V90M_STOP_RATE;
    return V90M_STOP_OTHER;
}

/* the receiver as the engine stopped: its error, the level out of its
 * equaliser against a 4-point symbol's (v34up.h: the signal watch counts
 * under an eighth of QRX_REF^2, -12 dB), how long that watch had counted */
static void rx_figures(const v34up_t *u, int sym_rate, v90m_data_end *e)
{
    int v = probe_db10(65536, u->rx.mse > 0 ? u->rx.mse : 1);
    e->snr_db10 = v < 0 ? 0 : v > 600 ? 600 : v;
    e->level_db10 = probe_db10(u->zpw > 0 ? u->zpw : 1, 2 * (int64_t)QRX_REF * QRX_REF);
    e->quiet_ms = sym_rate > 0 ? (int)((int64_t)u->quiet * 1000 / sym_rate) : 0;
}

static void in_retrain(v90m_data_end *e, v90m_phase ph)
{
    e->stage = V90M_STAGE_RETRAIN; e->retrain_phase = ph;
}

/* V.34's engine (either role): where it stopped. A retrain's Phases 3 and
 * 4 run in a new engine (not in a renegotiation, before data mode) */
static void dx_stage(const v34dx_t *d, v90m_data_end *e)
{
    int note = d->stop_note, st = note & DX_STOPPED ? note & 0xFF : (int)d->state;
    uint32_t at = d->now - d->t;            /* where it stopped (t counts from there) */
    if (!d->in_reneg && st < DX_DATA) { in_retrain(e, st <= DX_P3_RX ? V90M_PHASE_PHASE3 : V90M_PHASE_PHASE4); return; }
    rx_figures(&d->up, d->cfg.sym_rate, e);
    if (!d->in_reneg) { e->stage = V90M_STAGE_DATA; return; }
    switch (st) {
    case DX_RN_S:   e->stage = V90M_STAGE_RENEG_S; break;
    case DX_P4_TRN: e->stage = V90M_STAGE_RENEG_TRAIN; break;
    case DX_P4_MP:  e->stage = V90M_STAGE_RENEG_MP; break;
    default:        e->stage = V90M_STAGE_RENEG_B1; break;     /* DX_P4_E */
    }
    e->reneg_far = (note & DX_NOTE_FAR) != 0;
    e->reneg_ms = st == DX_RN_S ? 0 : (int)(clk_diff(at, d->t_neg) / 8);
    if (e->stage == V90M_STAGE_RENEG_B1) { e->tx_again = (note & DX_STOPPED_TX) != 0; e->rx_again = (note & DX_STOPPED_RX) != 0; }
    if (d->got_far_mp) e->far_ask_bps = 2400 * (d->cfg.answer ? d->far_mp.max_ac : d->far_mp.max_ca);
    /* what went out: a cleardown's MP carries no rate (load_mp) */
    if ((st == DX_P4_MP || st == DX_P4_E) && !d->clearing && !d->far_clear)
        e->our_rx_bps = 2400 * (d->cfg.answer ? d->mp.max_ca : d->mp.max_ac);
}

/* V.90's engine: where it stopped */
static void p34_stage(const p34d_t *p, v90m_data_end *e)
{
    int note = p->stop_note, st = note & P34_STOPPED ? note & 0xFF : (int)p->state;
    uint32_t at = p->now - p->t;
    /* SIL and RT are Phase 4 states too when a protocol-error caller got
     * there outside a renegotiation; they are not data mode (ANS-B8) */
    if (!p->in_reneg && st != P34_DATA) { in_retrain(e, st < P34_RI ? V90M_PHASE_PHASE3 : V90M_PHASE_PHASE4); return; }
    rx_figures(&p->up, p->cfg.sym_rate, e);
    if (!p->in_reneg) { e->stage = V90M_STAGE_DATA; return; }
    switch (st) {
    case P34_RENEG_S: e->stage = V90M_STAGE_RENEG_S; break;
    case P34_RD:      e->stage = V90M_STAGE_RENEG_TRAIN; break;
    case P34_ED:      e->stage = V90M_STAGE_RENEG_B1; break;
    default:          e->stage = V90M_STAGE_RENEG_MP; break;      /* MP, MP', SIL, RT */
    }
    e->reneg_far = (note & P34_NOTE_FAR) != 0;
    e->reneg_ms = st == P34_RENEG_S ? 0 : (int)(clk_diff(at, p->t_mark) / 8);
    if (e->stage == V90M_STAGE_RENEG_B1) { e->tx_again = (note & P34_STOPPED_TX) != 0; e->rx_again = (note & P34_STOPPED_RX) != 0; }
    if (p->got_cp) e->far_ask_bps = p->down_rate;
    if (st != P34_RENEG_S && st != P34_RD) e->our_rx_bps = 2400 * p->mp.max_rate;
}

/* x2's engine (0.8.0): where it stopped (x2d's stop_stage). A retrain due
 * past the limit is reported at the stage it was due in; one under way at
 * the end by the phase it was in (its exchange is x2's Phase 2) */
static void x2_stage(const x2d_t *d, v90m_data_end *e)
{
    switch (d->stop_stage) {
    case X2D_STAGE_NONE:        return;
    case X2D_STAGE_RT:          in_retrain(e, V90M_PHASE_PHASE2); return;
    case X2D_STAGE_RT3:         in_retrain(e, V90M_PHASE_PHASE3); return;
    case X2D_STAGE_RT4:         in_retrain(e, V90M_PHASE_PHASE4); return;
    case X2D_STAGE_DATA:        rx_figures(&d->up, d->sym_rate, e); e->stage = V90M_STAGE_DATA; return;
    case X2D_STAGE_RENEG_S:     e->stage = V90M_STAGE_RENEG_S; break;
    case X2D_STAGE_RENEG_TRAIN: e->stage = V90M_STAGE_RENEG_TRAIN; break;
    case X2D_STAGE_RENEG_MP:    e->stage = V90M_STAGE_RENEG_MP; break;
    default:                    e->stage = V90M_STAGE_RENEG_B1; break;
    }
    rx_figures(&d->up, d->sym_rate, e);
    e->reneg_far = 1;           /* x2's rate change is always the client's */
    e->reneg_ms = e->stage == V90M_STAGE_RENEG_S ? 0 : -1;     /* (we send nothing before its MP) */
    if (d->got_mp) {
        x2map_t m;
        x2map_init(&m, d->index, d->pad_mode, 0);
        e->far_ask_bps = x2map_bits(&m) * 8000 / X2MAP_N;
    }
    if (e->stage == V90M_STAGE_RENEG_B1) { e->tx_again = d->tx_ready; e->rx_again = d->up.rx_ready; }
}

void diag_data_end_answer(const answer_t *a, const diag_track_t *t, int code, v90m_end end, v90m_data_end *e)
{
    const v34ans_t *v = &a->v34;
    switch (t->iphase) {
    case ANS_P2: case ANS_RETRAIN:      /* a retrain's Phase 2: V.90's (also after V.34 from INFO1a) */
        /* (0.8.0) the retrain our unanswered Rd began, failed: the caller
         * gone, reported where the Rd went unanswered (V.92: no report) */
        if (end == V90M_END_LOST && (a->rd_gone & ANS_RD_PENDING)) {
            if (a->modulation != ANS_MOD_V90) return;
            p34_stage(&a->p34, e);
            e->check = V90M_STOP_SIGNAL;
            return;
        }
        in_retrain(e, V90M_PHASE_PHASE2);
        break;
    case ANS_P3: case ANS_V90:          /* V.90: a retrain's Phases 3 and 4, data mode */
        p34_stage(&a->p34, e);
        break;
    case ANS_X2:                        /* x2 (0.8.0) */
        x2_stage(&a->u.x2, e);
        if (e->stage == V90M_STAGE_NONE) return;
        break;
    case ANS_V34:
        if (v->state == V34A_X2 || v->state == V34A_K56) return;
        if (v->state == V34A_PHASE2 || (v->state == V34A_ENDED && v->error == V34A_ERR_PHASE2)) in_retrain(e, V90M_PHASE_PHASE2);
        else dx_stage(&v->dx, e);
        break;
    default:
        return;     /* not V.34 or V.90 */
    }
    e->check = stop_of(end, code);
}

void diag_data_end_orig(const orig_t *o, const diag_track_t *t, int code, v90m_end end, v90m_data_end *e)
{
    const v34orig_t *v = &o->e.v34;
    if (t->iphase != ORIG_V34) return;  /* V.34 alone of the calling modem's */
    if (v->state == V34O_PHASE2 || (v->state == V34O_ENDED && v->error == V34O_ERR_PHASE2)) in_retrain(e, V90M_PHASE_PHASE2);
    else dx_stage(&v->dx, e);
    e->check = stop_of(end, code);
}
