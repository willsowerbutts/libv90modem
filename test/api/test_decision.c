/* The link supervisor's decision records (0.9.0, #23 stage 1):
 * V90M_EV_DECISION and v90m_get_decision, through calls between two of ours
 * (test/callpair.h):
 *   - V.34: the noise the answerer hears raised 20 dB in data mode: its
 *     error watch's records (a renegotiation at the same rate first, then a
 *     lower rate: the watch's drop or, as here, the step its B1 brings at
 *     the noisier line), one event each, in order, with the rates, the cause
 *     and the line as measured; the noise back down: an up-step's;
 *   - V.32bis: the same step: its policy's drop;
 *   - the event only with V90M_OPT_DECISION_EVENTS (in .options; in
 *     .modulations V90M_EINVAL): one a record with it, none without, the
 *     records kept either way;
 *   - the host's link counts (v90m_link_report) in the records after it;
 *   - none waiting: V90M_ESTATE; NULL, a short size: V90M_EINVAL; a smaller
 *     size its prefix; five decisions unread (the engine's note written
 *     directly): the four newest kept, the sequence showing the gap.
 * Linked with the development archive (api/v90modem_priv.h). */
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "v90modem.h"
#include "test.h"
#include "../../api/v90modem_priv.h"
#include "callpair.h"

static long events;
static int ev_on;
static void on_ev(void *u, v90m_event ev) { (void)u; if (ev_on && ev == V90M_EV_DECISION) events++; }

#define MAXR 32
static v90m_decision rec[MAXR];
static int nrec;

static void show(const v90m_decision *d)
{
    printf("  %u at %.2f s: %s, %s (%s); rx %d -> %d; snr %d avg %d margin %d step %d best %d evid %03x; link %s%u\n",
           (unsigned)d->seq, d->ms / 1000.0, v90m_rule_name(d->rule), v90m_action_name(d->action), v90m_cause_name(d->cause),
           d->rx_bps, d->rx_bps_to, d->snr_db10, d->avg_db10, d->margin_db10, d->step_db10, d->best_db10, d->evid,
           d->link.size ? "I " : "none ", d->link.size ? d->link.i_sent : 0u);
}

static void drain(v90m_t *m)
{
    v90m_decision d;
    while (v90m_get_decision(m, &d, sizeof d) > 0) { show(&d); if (nrec < MAXR) rec[nrec++] = d; }
}

/* a cp_end's configuration again, with our event hook (cp_init made it);
 * opt: V90M_OPT_DECISION_EVENTS */
static void hook(cp_end_t *e, v90m_role role, unsigned mods, int opt)
{
    v90m_cfg c;
    v90m_cfg_default(&c);
    c.role = role; c.modulations = mods;
    c.getbit = cp_get; c.putbit = cp_put; c.user = e; c.on_event = on_ev;
    if (opt) c.options = V90M_OPT_DECISION_EVENTS;
    CHECK_EQ_I(v90m_reset(e->m, &c), V90M_OK);
}

static int find(int rule, int from) { int i; for (i = from; i < nrec; i++) if ((int)rec[i].rule == rule) return i; return -1; }

static void step_call(const char *name, unsigned mods, v90m_conn conn, int opt)
{
    static cpair_t p;
    bearer_cfg bc;
    long k;
    int i, ok = 1, isv32 = conn == V90M_CONN_V32BIS;
    printf("%s\n", name);
    nrec = 0; events = 0;
    bearer_cfg_clear(&bc);
    bc.noise_a = bc.noise_b = 20;
    if (cp_init(&p, mods, mods, conn, &bc)) { CHECK(0); return; }
    hook(&p.a, V90M_ROLE_ANSWER, mods, opt);
    ev_on = 1;
    while (p.t_data < 0 && p.k < 8000L * 40) if (!cp_step(&p)) break;
    CHECK(p.t_data >= 0);
    k = p.t_data + 8000L * 25;
    while (p.k < k && cp_step(&p)) drain(p.a.m);
    CHECK_EQ_I(nrec, 0);                                /* a clean line: nothing decided */
    p.line.c.noise_a *= isv32 ? 30 : 10;                /* +20 dB (V.32bis: +30, its own noise is low) */
    k = p.k + 8000L * 15;
    while (p.k < k && cp_step(&p)) drain(p.a.m);
    p.line.c.noise_a = 20;
    k = p.k + 8000L * (isv32 ? 140 : 80);               /* (an up-step waits out its hold-off) */
    while (p.k < k && cp_step(&p)) drain(p.a.m);
    printf("  %d records, %ld events (V90M_OPT_DECISION_EVENTS %s)\n", nrec, events, opt ? "on" : "off");
    CHECK(nrec >= 2); CHECK_EQ_I(events, opt ? (long)nrec : 0L);
    for (i = 0; i < nrec; i++) {
        ok &= rec[i].seq == (uint32_t)i + 1 && rec[i].size == sizeof rec[i] && rec[i].shadow == 0;
        ok &= i == 0 || rec[i].ms >= rec[i - 1].ms;
        ok &= rec[i].modulation == conn && rec[i].rx_bps > 0 && rec[i].tx_bps > 0;
        ok &= rec[i].snr_db10 != V90M_NA && rec[i].margin_db10 != V90M_NA;
    }
    CHECK(ok);
    if (isv32) {
        int dr = find(SUPR_V32_DROP, 0), up;
        CHECK(dr >= 0);
        if (dr >= 0) {
            CHECK_EQ_I(rec[dr].action, V90M_ACT_RATE_DOWN); CHECK_EQ_I(rec[dr].cause, V90M_CAUSE_RX_ERRORS);
            CHECK(rec[dr].rx_bps_to > 0 && rec[dr].rx_bps_to < rec[dr].rx_bps); CHECK(rec[dr].margin_db10 < 0);
        }
        up = find(SUPR_V32_UP, dr < 0 ? 0 : dr);
        CHECK(up > dr);
        if (up > dr) { CHECK_EQ_I(rec[up].action, V90M_ACT_RATE_UP); CHECK_EQ_I(rec[up].cause, V90M_CAUSE_RATE_UP); }
    } else {
        /* the drop: the error watch's, or the resync's own B1 undecodable
         * at the noisier line (a step under it), whichever came */
        int rs = find(SUPR_RESYNC, 0), dr = -1, up;
        for (i = rs < 0 ? 0 : rs; i < nrec && dr < 0; i++) if (rec[i].action == V90M_ACT_RATE_DOWN) dr = i;
        CHECK(rs >= 0); CHECK(dr > rs);
        if (rs >= 0) {
            CHECK_EQ_I(rec[rs].action, V90M_ACT_RENEG_SAME); CHECK_EQ_I(rec[rs].cause, V90M_CAUSE_RX_ERRORS);
            CHECK_EQ_I(rec[rs].rx_bps_to, 0); CHECK(rec[rs].margin_db10 < 0);
            CHECK(rec[rs].evid & V90M_EVID_STEP);
        }
        if (dr > rs) {
            CHECK_EQ_I(rec[dr].action, V90M_ACT_RATE_DOWN); CHECK(rec[dr].rx_bps_to > 0 && rec[dr].rx_bps_to < rec[dr].rx_bps);
        }
        up = find(SUPR_UP_STEP, dr < 0 ? 0 : dr);
        CHECK(up > dr);
        if (up > dr) { CHECK_EQ_I(rec[up].action, V90M_ACT_RATE_UP); CHECK(rec[up].rx_bps_to > rec[up].rx_bps); }
    }
    ev_on = 0;
    cp_free(&p);
}

/* the API's edges: none waiting, the arguments, a prefix, the queue's
 * overflow and the host's link counts (an engine's note written directly,
 * one a block) */
static void edges(void)
{
    static cpair_t p;
    bearer_cfg bc;
    v90m_decision d;
    v90m_link_counts lc;
    supnote_t *nt;
    int i, ok;
    printf("edges\n");
    {
        /* the option: in .options, not in .modulations */
        v90m_cfg c; v90m_t *m; int err;
        v90m_cfg_default(&c); c.options = V90M_OPT_DECISION_EVENTS;
        m = v90m_create(&c, &err); CHECK(m != NULL); v90m_destroy(m);
        v90m_cfg_default(&c); c.modulations |= V90M_OPT_DECISION_EVENTS;
        err = 99; m = v90m_create(&c, &err); CHECK(m == NULL); CHECK_EQ_I(err, V90M_EINVAL); v90m_destroy(m);
        printf("  V90M_OPT_DECISION_EVENTS taken in .options, V90M_EINVAL in .modulations\n");
    }
    bearer_cfg_clear(&bc);
    if (cp_init(&p, V90M_MOD_V34, V90M_MOD_V34, V90M_CONN_V34, &bc)) { CHECK(0); return; }
    CHECK_EQ_I(v90m_get_decision(p.a.m, &d, sizeof d), V90M_ESTATE);
    CHECK_EQ_I(v90m_get_decision(NULL, &d, sizeof d), V90M_EINVAL);
    CHECK_EQ_I(v90m_get_decision(p.a.m, NULL, sizeof d), V90M_EINVAL);
    CHECK_EQ_I(v90m_get_decision(p.a.m, &d, sizeof d.size - 1), V90M_EINVAL);
    CHECK_EQ_I(v90m_link_report(p.a.m, NULL), V90M_EINVAL);
    while (p.t_data < 0 && p.k < 8000L * 40) if (!cp_step(&p)) break;
    CHECK(p.t_data >= 0);
    nt = &v90m__answer(p.a.m)->v34.dx.note;
    for (i = 0; i < 5; i++) {
        memset(&lc, 0, sizeof lc);
        lc.size = sizeof lc; lc.i_sent = 100u + (unsigned)i; lc.peer_busy = i == 4;
        CHECK_EQ_I(v90m_link_report(p.a.m, &lc), V90M_OK);
        supnote(nt, SUPR_UP_REFUSED, SUPA_NONE, CEV_RATE_UP, 0);
        cp_step(&p);
    }
    ok = 1;
    for (i = 0; i < 4; i++) {
        memset(&d, 0xA5, sizeof d);
        CHECK_EQ_I(v90m_get_decision(p.a.m, &d, sizeof d), (int)sizeof d);
        ok &= d.seq == (uint32_t)i + 2 && d.rule == V90M_RULE_UP_REFUSED && d.action == V90M_ACT_NONE;
        ok &= d.link.size == sizeof d.link && d.link.i_sent == 101u + (unsigned)i && d.link.peer_busy == (i == 3);
    }
    CHECK(ok);
    CHECK_EQ_I(v90m_get_decision(p.a.m, &d, sizeof d), V90M_ESTATE);
    printf("  five unread: the four newest kept (seq 2 to 5), each with the link counts reported before it: %s\n", ok ? "yes" : "no");
    /* a program built against a smaller v90m_decision: its prefix */
    supnote(nt, SUPR_UP_REFUSED, SUPA_NONE, CEV_RATE_UP, 0);
    cp_step(&p);
    {
        static union { v90m_decision d; uint8_t b[sizeof(v90m_decision)]; } u;
        size_t cut = offsetof(v90m_decision, link), j;
        memset(&u, 0xA5, sizeof u);
        CHECK_EQ_I(v90m_get_decision(p.a.m, &u.d, cut), (int)sizeof u.d);
        CHECK_EQ_I(u.d.size, cut); CHECK_EQ_I((int)u.d.seq, 6);
        ok = 1;
        for (j = cut; j < sizeof u.b; j++) ok &= u.b[j] == 0xA5;
        CHECK(ok);
        printf("  a size cut before link: the prefix, the rest untouched: %s\n", ok ? "yes" : "no");
    }
    cp_free(&p);
}

int main(void)
{
    edges();
    step_call("v34", V90M_MOD_V34, V90M_CONN_V34, 1);
    step_call("v32bis", V90M_MOD_V32BIS | V90M_MOD_V22, V90M_CONN_V32BIS, 0);
    T_REPORT("decision");
}
