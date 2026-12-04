/* API-I1 (0.8.0, owner D-F3): v90m_get_status, the one versioned status
 * getter, against the 0.7 getters it holds (plan F14, Review Focus 4):
 *   - prefix: a program built against a smaller v90m_status (size cut at
 *     a member, or at size alone) gets exactly that prefix, the octets
 *     after it untouched, s->size the octets filled; a larger size (a
 *     later program) gets the library's own and zeros past it; the return is always the
 *     library's sizeof; NULL m or s, a size under sizeof(size_t):
 *     V90M_EINVAL, nothing written;
 *   - field for field: every member octet for octet as its getter fills it
 *     at the same moment (test/api/statuscheck.h), once a second and at the
 *     call's own moments (the first sample, connected, a second into data,
 *     the cleardown asked, the end) of a V.90 and a V.92 call between two
 *     of the library's modems (test/callpair.h, both ends), an x2 call
 *     (sim/x2call) and a K56flex one (sim/k56call) against the answerer;
 *     HST's in test_answer_hst (once a second of every case);
 *   - 0.8.1's appended tx_sym_rate / rx_sym_rate: V.34 at 3429 both ways
 *     at 33600 and at 3200 with V90M_OPT_V34_NO_3429, both ends; V.90's
 *     V.34 upstream (3429, the answerer's rx and the caller's tx; 3200
 *     with the option at both ends) and PCM downstream, V.92's PCM both ways, x2's and
 *     K56flex's 3200 upstream; 0 before data mode, held after the end; a
 *     program built against 0.8.0's v90m_status gets its prefix alone.
 *   - 0.9.0's appended echo (v90m_get_echo): V.34's cancellers at both
 *     ends, the V.90 answerer's near one alone (no powers), none for V.92's
 *     PCM upstream nor the V.90 / V.92 caller; before data mode none; its
 *     size versioning (a smaller size's prefix, a larger one zeroed).
 * 0.7.7's examples as released (test/fixtures/examples-0.7.7, from the
 * v0.7.7 tag) compile and link against this header (make check's
 * test-examples builds them). */
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "v90modem.h"
#include "test.h"
#include "../../api/v90modem_priv.h"   /* (the V.34 MPs pushed to 33600: v34_symrates) */
#include "callpair.h"
#include "x2call.h"
#include "k56call.h"
#include "statuscheck.h"

static void prefix(void)
{
    v90m_cfg c; v90m_t *m; int err;
    v90m_status s, full;
    size_t cut[3], k, i;
    printf("prefix\n");
    v90m_cfg_default(&c);
    m = v90m_create(&c, &err);
    CHECK(m != NULL);
    if (!m) return;
    memset(&full, 0, sizeof full);
    CHECK_EQ_I(v90m_get_status(m, &full, sizeof full), (int)sizeof full);
    CHECK_EQ_I(full.size, sizeof full);
    cut[0] = sizeof s.size; cut[1] = offsetof(v90m_status, k56); cut[2] = offsetof(v90m_status, negotiation);
    for (k = 0; k < 3; k++) {
        int ok = 1;
        memset(&s, 0xA5, sizeof s);
        CHECK_EQ_I(v90m_get_status(m, &s, cut[k]), (int)sizeof s);
        CHECK_EQ_I(s.size, cut[k]);
        ok = memcmp((const uint8_t *)&s + sizeof s.size, (const uint8_t *)&full + sizeof s.size, cut[k] - sizeof s.size) == 0;
        for (i = cut[k]; i < sizeof s; i++) ok &= ((const uint8_t *)&s)[i] == 0xA5;
        CHECK(ok);
        printf("  size %3lu of %lu: the prefix, the rest untouched: %s\n", (unsigned long)cut[k],
               (unsigned long)sizeof s, ok ? "yes" : "no");
    }
    {
        /* a later program's larger struct: the library's own part filled,
         * the members it does not know zeroed */
        static union { v90m_status s; uint8_t b[sizeof(v90m_status) + 64]; } big;
        int ok = 1;
        memset(&big, 0xA5, sizeof big);
        CHECK_EQ_I(v90m_get_status(m, &big.s, sizeof big.b), (int)sizeof s);
        CHECK_EQ_I(big.s.size, sizeof s);
        for (i = sizeof s; i < sizeof big.b; i++) ok &= big.b[i] == 0;
        CHECK(ok);
    }
    memset(&s, 0xA5, sizeof s);
    CHECK_EQ_I(v90m_get_status(m, &s, sizeof s.size - 1), V90M_EINVAL);
    CHECK_EQ_I(((const uint8_t *)&s)[0], 0xA5);
    CHECK_EQ_I(v90m_get_status(m, NULL, sizeof s), V90M_EINVAL);
    CHECK_EQ_I(v90m_get_status(NULL, &s, sizeof s), V90M_EINVAL);
    CHECK_EQ_I(((const uint8_t *)&s)[0], 0xA5);
    printf("  sizeof(v90m_status) %lu; short size, NULL m, NULL s: V90M_EINVAL\n", (unsigned long)sizeof s);
    v90m_destroy(m);
}

/* 0.8.1: v90m_status.tx_sym_rate / rx_sym_rate of one end */
static void sym_of(const v90m_t *m, int *tx, int *rx)
{
    v90m_status s;
    memset(&s, 0, sizeof s);
    v90m_get_status(m, &s, sizeof s);
    *tx = s.tx_sym_rate; *rx = s.rx_sym_rate;
}

/* 0.9.0: v90m_get_echo of one end, printed; want_valid 1: live, 0: none
 * (every figure -1). near_only: the far canceller's -1, and the powers
 * (V.90's upstream measures neither). echo 1: a hybrid behind this end's
 * line, so its near canceller has a model; 0: a clean line, none (peak and
 * loss -1); -1: noise and no hybrid, whatever it learnt of the noise */
static void echo_check(const v90m_t *m, const char *who, int want_valid, int near_only, int echo)
{
    v90m_echo e;
    memset(&e, 0xA5, sizeof e);
    CHECK_EQ_I(v90m_get_echo(m, &e, sizeof e), (int)sizeof e);
    CHECK_EQ_I(e.size, sizeof e); CHECK_EQ_I(e.reserved0, 0);
    printf("  echo, %s: valid %d, in %d res %d, near %d+%d loss %d, far %d+%d loss %d\n", who, e.valid,
           e.in_db10, e.res_db10, e.near_delay, e.near_peak, e.near_loss_db10, e.far_delay, e.far_peak, e.far_loss_db10);
    CHECK_EQ_I(e.valid, want_valid);
    if (!want_valid) {
        CHECK(e.in_db10 == -1 && e.res_db10 == -1 && e.near_delay == -1 && e.near_peak == -1 && e.near_loss_db10 == -1
              && e.far_delay == -1 && e.far_peak == -1 && e.far_loss_db10 == -1);
        return;
    }
    CHECK(e.near_delay >= 0);
    if (echo) { CHECK(e.near_peak >= 0); CHECK(e.near_loss_db10 >= 0); }
    else if (echo == 0) { CHECK(e.near_peak == -1 && e.near_loss_db10 == -1); }
    if (near_only) { CHECK(e.in_db10 == -1 && e.res_db10 == -1 && e.far_delay == -1 && e.far_peak == -1 && e.far_loss_db10 == -1); }
    else { CHECK(e.in_db10 >= 0); CHECK(e.res_db10 >= e.in_db10); }
}

/* in data mode of a V.90 or V.92 call between two of ours: the PCM
 * direction 8000, V.90's V.34 upstream want_up (3429 by default since
 * 0.9.0, 3200 with V90M_OPT_V34_NO_3429), the same at both ends */
static void sym_pair_check(const v90m_t *a, const v90m_t *b, v90m_conn conn, int want_up)
{
    int atx, arx, btx, brx;
    sym_of(a, &atx, &arx); sym_of(b, &btx, &brx);
    printf("  symbols a second: answerer tx %d rx %d, caller tx %d rx %d\n", atx, arx, btx, brx);
    CHECK_EQ_I(atx, 8000); CHECK_EQ_I(brx, 8000);
    if (conn == V90M_CONN_V92) { CHECK_EQ_I(arx, 8000); CHECK_EQ_I(btx, 8000); }
    else { CHECK_EQ_I(arx, want_up); CHECK_EQ_I(btx, arx); }
}

/* a call between two of ours: both ends looked at */
static void pair(const char *name, unsigned mods, v90m_conn conn, int want_up)
{
    static cpair_t p;
    bearer_cfg bc;
    long n0 = sc_points, b0 = sc_bad, k_end;
    printf("%s\n", name);
    bearer_cfg_clear(&bc);
    if (cp_init(&p, mods, mods, conn, &bc)) { CHECK(0); return; }
    getters_same(p.a.m, "first sample"); getters_same(p.b.m, "first sample");
    echo_check(p.a.m, "answerer, first sample", 0, 0, 0);
    while (p.t_data < 0 && p.k < 8000L * 40) {
        if (!cp_step(&p)) break;
        if (p.k % 8000 == 0) { getters_same(p.a.m, "start-up"); getters_same(p.b.m, "start-up"); }
    }
    CHECK(p.t_data >= 0);
    getters_same(p.a.m, "data"); getters_same(p.b.m, "data");
    sym_pair_check(p.a.m, p.b.m, conn, want_up);
    echo_check(p.a.m, "answerer", conn == V90M_CONN_V90, 1, 0);
    echo_check(p.b.m, "caller", 0, 0, 0);
    k_end = p.k + 8000L;
    while (p.k < k_end && cp_step(&p)) ;
    getters_same(p.a.m, "data + 1 s"); getters_same(p.b.m, "data + 1 s");
    CHECK_EQ_I(v90m_cleardown(p.a.m), V90M_OK);
    getters_same(p.a.m, "cleardown"); getters_same(p.b.m, "cleardown");
    k_end = p.k + 8000L * 10;
    while (p.k < k_end && cp_step(&p)) if (p.k % 8000 == 0) { getters_same(p.a.m, "clearing"); getters_same(p.b.m, "clearing"); }
    CHECK(p.a.s.end != V90M_END_NONE || p.b.s.end != V90M_END_NONE);     /* (cp_step stops at the first end) */
    getters_same(p.a.m, "end"); getters_same(p.b.m, "end");
    printf("  %ld moments, both ends, %ld with a member off its getter; ended %d / %d\n",
           sc_points - n0, sc_bad - b0, (int)p.a.s.end, (int)p.b.s.end);
    CHECK(sc_points - n0 >= 12);
    cp_free(&p);
}

static int ones_get(void *u) { (void)u; return 1; }
static void bits_put(void *u, int b) { (void)u; (void)b; }

/* the answerer against a simulated x2 (k56 0) or K56flex (k56 1) client */
static void client(const char *name, int k56)
{
    static x2call_t x;
    static k56call_t kc;
    static uint8_t down[64];
    v90m_cfg c; v90m_state st;
    v90m_t *m; int err;
    long n, n0 = sc_points, b0 = sc_bad, data_at = -1, clear_at = -1;
    int sym_tx = -1, sym_rx = -1, sym0_tx, sym0_rx;
    uint8_t rx = 0xff, tx;
    printf("%s\n", name);
    v90m_cfg_default(&c);
    c.modulations |= k56 ? V90M_MOD_K56 | V90M_OPT_K56_V2_ONLY : V90M_MOD_X2;
    c.getbit = ones_get; c.putbit = bits_put;
    m = v90m_create(&c, &err);
    CHECK(m != NULL);
    if (!m) return;
    if (k56) {
        k56call_cfg kcf;
        k56call_default(&kcf, 3000);
        kcf.rate = 1; kcf.getbit = ones_get; kcf.putbit = bits_put;
        k56call_init(&kc, &kcf);
        memset(down, 0xff, sizeof down);
    } else {
        x2call_cfg xc;
        memset(&xc, 0, sizeof xc);
        xc.level = 3000; xc.max_index = 1; xc.up_mask = 0x03FE;
        xc.getbit = ones_get; xc.putbit = bits_put;
        x2call_init(&x, &xc);
        memset(down, 0x7f, sizeof down);
    }
    getters_same(m, "first sample");
    sym_of(m, &sym0_tx, &sym0_rx);
    for (n = 0; n < 8000L * 40; n++) {
        int16_t s;
        v90m_process_g711(m, &rx, &tx, 1);
        down[n & 63] = tx;
        s = k56 ? k56call_tick(&kc, down[(n - 30) & 63]) : x2call_tick(&x, down[(n - 30) & 63]);
        rx = v90m_g711_encode(0, (int16_t)(s / 2));
        v90m_get_state(m, &st);
        if (n % 8000 == 0) getters_same(m, "once a second");
        if (st.connected && data_at < 0) { data_at = n; getters_same(m, "connected"); sym_of(m, &sym_tx, &sym_rx); }
        if (data_at >= 0 && n == data_at + 8000) {
            getters_same(m, "data + 1 s");
            CHECK_EQ_I(v90m_cleardown(m), V90M_OK);
            clear_at = n;
            getters_same(m, "cleardown");
        }
        if (st.end != V90M_END_NONE) break;
    }
    getters_same(m, "end");
    CHECK(data_at > 0); CHECK(clear_at > 0);
    CHECK_EQ_I(st.modulation, k56 ? V90M_CONN_K56FLEX : V90M_CONN_X2);
    printf("  %ld moments, %ld with a member off its getter; data at %.2f s, end %d\n",
           sc_points - n0, sc_bad - b0, data_at / 8000.0, (int)st.end);
    CHECK(sc_points - n0 >= 6);
    {
        /* 0.8.1: PCM down, the client's V.34 upstream at 3200 (x2's marker
         * index 4; K56flex 3200 only); 0 before data mode, held after the end */
        int etx, erx;
        sym_of(m, &etx, &erx);
        printf("  symbols a second: before data tx %d rx %d, connected tx %d rx %d, after the end tx %d rx %d\n",
               sym0_tx, sym0_rx, sym_tx, sym_rx, etx, erx);
        CHECK_EQ_I(sym0_tx, 0); CHECK_EQ_I(sym0_rx, 0);
        CHECK_EQ_I(sym_tx, 8000); CHECK_EQ_I(sym_rx, 3200);
        CHECK_EQ_I(etx, sym_tx); CHECK_EQ_I(erx, sym_rx);
    }
    v90m_destroy(m);
}

/* v90m_cfg.options (0.8.0, the controller's addition to F14): the V90M_OPT_*
 * bits in their own field, still taken in .modulations; a bit there that is
 * no option is V90M_EINVAL. The same call with V90M_OPT_NEG_EVENTS in one
 * field or the other: the same events, the same samples sent */
static long neg_ev[2];
static int neg_which;
static void neg_on_event(void *user, v90m_event ev) { (void)user; if (ev == V90M_EV_NEGOTIATION) neg_ev[neg_which]++; }

static uint32_t opt_call(int in_options)
{
    static cpair_t p;
    bearer_cfg bc;
    v90m_cfg c;
    uint32_t h = 2166136261u;
    long k_end;
    bearer_cfg_clear(&bc);
    if (cp_init(&p, V90M_MOD_V90 | V90M_MOD_V34, V90M_MOD_V90 | V90M_MOD_V34, V90M_CONN_V90, &bc)) { CHECK(0); return 0; }
    v90m_cfg_default(&c);
    c.role = V90M_ROLE_ANSWER; c.modulations = V90M_MOD_V90 | V90M_MOD_V34;
    if (in_options) c.options = V90M_OPT_NEG_EVENTS; else c.modulations |= V90M_OPT_NEG_EVENTS;
    c.getbit = cp_get; c.putbit = cp_put; c.user = &p.a; c.on_event = neg_on_event;
    CHECK_EQ_I(v90m_reset(p.a.m, &c), V90M_OK);
    neg_which = in_options;
    k_end = 8000L * 12;
    while (p.k < k_end && cp_step(&p)) { h = (h ^ (uint16_t)p.b_rx) * 16777619u; }
    cp_free(&p);
    return h;
}

static void options_field(void)
{
    v90m_cfg c; v90m_t *m; int err;
    static const uint32_t opts[] = { V90M_OPT_V34_TX_CAP, V90M_OPT_K56_V2_ONLY, V90M_OPT_K56_V1, V90M_OPT_HST_XID,
                                     V90M_OPT_NO_QC, V90M_OPT_NEG_EVENTS, V90M_OPT_X2_SERVER_RETRAIN, V90M_OPT_X2_ALAW,
                                     V90M_OPT_X2_UP31200, V90M_OPT_K56_REAL, V90M_OPT_K56_V1_NO_TRN1B, V90M_OPT_K56_ALAW,
                                     V90M_OPT_V23_HALF, V90M_OPT_V23_CALLER_FWD, V90M_OPT_DECISION_EVENTS };
    size_t i;
    int ok = 1;
    uint32_t h0, h1;
    printf("options_field\n");
    for (i = 0; i < sizeof opts / sizeof opts[0]; i++) {
        v90m_cfg_default(&c); c.options = opts[i];
        m = v90m_create(&c, &err);
        ok &= m != NULL;
        v90m_destroy(m);
    }
    CHECK(ok);
    v90m_cfg_default(&c); c.options = V90M_MOD_V90;           /* a modulation is no option */
    err = 99; m = v90m_create(&c, &err); CHECK(m == NULL); CHECK_EQ_I(err, V90M_EINVAL); v90m_destroy(m);
    v90m_cfg_default(&c); c.options = 0x8000u;                 /* no option at all (0x80000000 is one since 0.8.0 F19) */
    err = 99; m = v90m_create(&c, &err); CHECK(m == NULL); CHECK_EQ_I(err, V90M_EINVAL); v90m_destroy(m);
    v90m_cfg_default(&c);
    CHECK_EQ_I(c.options, 0);
    h0 = opt_call(0); h1 = opt_call(1);
    printf("  every option valid in .options: %s; a modulation or an unknown bit there: V90M_EINVAL\n", ok ? "yes" : "no");
    printf("  V90M_OPT_NEG_EVENTS in .modulations / in .options: %ld / %ld negotiation events, the caller heard %s\n",
           neg_ev[0], neg_ev[1], h0 == h1 ? "the same" : "something else");
    CHECK(neg_ev[0] > 0); CHECK_EQ_I(neg_ev[0], neg_ev[1]); CHECK(h0 == h1);
}

/* force_n > 0: both ends' MPs ask force_n x 2400 for what they receive,
 * set as each MP is made (v34dx's set_mp_limits, between the measure and
 * the MP's first bit), as test/test_v34_3429.c does: through the API both
 * ends send codec values, whose quantising leaves TRN's rate rule 31200 at
 * 3429 at most, so that 33600 is carried through the codec all the same
 * (the report under test there, not the rule) */
static void top_mp(v34dx_t *d, int force_n)
{
    uint8_t *rx;
    if (!force_n || d->state != DX_P4_MP || !d->tx_next || d->in_reneg) return;
    rx = d->cfg.answer ? &d->mp.max_ca : &d->mp.max_ac;
    if (*rx < force_n) *rx = (uint8_t)force_n;
}

/* 0.8.1: a V.34 call between two of ours on a clean line (no noise), the
 * symbol rates of both ends: 3429 both ways at 33600 by default (the MPs
 * asking 33600, above); with V90M_OPT_V34_NO_3429 at the answerer (and so a
 * caller whose far end does not allow 3429) 3200, by the rule alone. 0
 * before data mode; held after the end. And a program built against
 * 0.8.0's v90m_status (its sizeof) gets exactly the prefix it knows. */
static void v34_symrates(const char *name, unsigned opt_a, int force_n, int want_sym, int want_bps)
{
    static cpair_t p;
    bearer_cfg bc;
    int a0t, a0r, atx, arx, btx, brx, etx, erx;
    long k_end;
    printf("%s\n", name);
    bearer_cfg_clear(&bc);
    if (cp_init(&p, V90M_MOD_V34 | opt_a, V90M_MOD_V34, V90M_CONN_V34, &bc)) { CHECK(0); return; }
    sym_of(p.a.m, &a0t, &a0r);
    while (p.t_data < 0 && p.k < 8000L * 40) {
        if (!cp_step(&p)) break;
        top_mp(&v90m__answer(p.a.m)->v34.dx, force_n);
        if (v90m__orig(p.b.m)->phase == ORIG_V34) top_mp(&v90m__orig(p.b.m)->e.v34.dx, force_n);
    }
    CHECK(p.t_data >= 0);
    echo_check(p.a.m, "answerer", 1, 0, 0);
    echo_check(p.b.m, "caller", 1, 0, 0);
    sym_of(p.a.m, &atx, &arx); sym_of(p.b.m, &btx, &brx);
    printf("  data at %.2f s: answerer %d / %d bit/s, symbols tx %d rx %d; caller %d / %d bit/s, tx %d rx %d\n",
           p.t_data / 8000.0, p.a.s.tx_bps, p.a.s.rx_bps, atx, arx, p.b.s.tx_bps, p.b.s.rx_bps, btx, brx);
    CHECK_EQ_I(a0t, 0); CHECK_EQ_I(a0r, 0);
    CHECK_EQ_I(atx, want_sym); CHECK_EQ_I(arx, want_sym); CHECK_EQ_I(btx, want_sym); CHECK_EQ_I(brx, want_sym);
    CHECK_EQ_I(p.a.s.tx_bps, want_bps); CHECK_EQ_I(p.a.s.rx_bps, want_bps);
    CHECK_EQ_I(p.b.s.tx_bps, want_bps); CHECK_EQ_I(p.b.s.rx_bps, want_bps);
    {
        /* 0.8.0's v90m_status: its members end where pad_080 begins, its
         * sizeof that rounded up to size_t's alignment (its widest
         * member): 352 on x86-64, 344 on i386. The symbol rates start at or
         * past it, so a 0.8.0 library's return (its sizeof) is under
         * their end: a program can tell */
        size_t old = (offsetof(v90m_status, pad_080) + sizeof(size_t) - 1) / sizeof(size_t) * sizeof(size_t), i;
        v90m_status s, full;
        int ok;
#if defined(__x86_64__)
        size_t expect = 352;
#elif defined(__i386__)
        size_t expect = 344;
#else
        size_t expect = old;
#endif
        CHECK_EQ_I((int)old, (int)expect);
        CHECK(offsetof(v90m_status, tx_sym_rate) >= old);
        CHECK(offsetof(v90m_status, rx_sym_rate) == offsetof(v90m_status, tx_sym_rate) + sizeof(int));
        memset(&full, 0xA5, sizeof full);
        CHECK_EQ_I(v90m_get_status(p.a.m, &full, sizeof full), (int)sizeof full);
        CHECK_EQ_I(full.pad_080, 0);
        CHECK(sizeof full >= offsetof(v90m_status, rx_sym_rate) + sizeof(int));
        memset(&s, 0xA5, sizeof s);
        CHECK_EQ_I(v90m_get_status(p.a.m, &s, old), (int)sizeof s);
        CHECK_EQ_I(s.size, old);
        ok = memcmp((const uint8_t *)&s + sizeof s.size, (const uint8_t *)&full + sizeof s.size, old - sizeof s.size) == 0;
        for (i = old; i < sizeof s; i++) ok &= ((const uint8_t *)&s)[i] == 0xA5;
        CHECK(ok);
        CHECK_EQ_I(s.state.tx_bps, want_bps);
        printf("  0.8.0's size: the prefix, the symbol rates untouched: %s\n", ok ? "yes" : "no");
    }
    CHECK_EQ_I(v90m_cleardown(p.a.m), V90M_OK);
    k_end = p.k + 8000L * 10;
    while (p.k < k_end && cp_step(&p)) ;
    CHECK(p.a.s.end != V90M_END_NONE || p.b.s.end != V90M_END_NONE);
    sym_of(p.a.m, &etx, &erx);
    printf("  after the end: answerer tx %d rx %d\n", etx, erx);
    CHECK_EQ_I(etx, want_sym); CHECK_EQ_I(erx, want_sym);
    cp_free(&p);
}

/* 0.9.0: v90m_get_echo with a hybrid at the caller's end (the answerer's
 * own signal back from it, 16 samples behind the bearer): the answerer's
 * near canceller holds a model of it, in V.34 (with the powers) and V.90
 * (near only); the caller, with no hybrid of its own on the line, none */
static void echo_call(const char *name, unsigned mods, v90m_conn conn)
{
    static cpair_t p;
    bearer_cfg bc;
    printf("%s\n", name);
    bearer_cfg_clear(&bc);
    bc.noise_a = bc.noise_b = 20; bc.echo_b = 0.1; bc.echo_b_delay = 16;
    if (cp_init(&p, mods, mods, conn, &bc)) { CHECK(0); return; }
    while (p.t_data < 0 && p.k < 8000L * 40) if (!cp_step(&p)) break;
    CHECK(p.t_data >= 0);
    echo_check(p.a.m, "answerer", 1, conn == V90M_CONN_V90, 1);
    echo_check(p.b.m, "caller", conn == V90M_CONN_V34, 0, -1);
    {
        /* a program built against a smaller v90m_echo: its prefix, the rest
         * untouched; a larger one: the rest zeroed; the arguments */
        static union { v90m_echo e; uint8_t b[sizeof(v90m_echo) + 16]; } u;
        v90m_echo full;
        size_t cut = offsetof(v90m_echo, far_delay), j;
        int ok = 1;
        CHECK_EQ_I(v90m_get_echo(p.a.m, &full, sizeof full), (int)sizeof full);
        memset(&u, 0xA5, sizeof u);
        CHECK_EQ_I(v90m_get_echo(p.a.m, &u.e, cut), (int)sizeof full);
        CHECK_EQ_I(u.e.size, cut);
        ok &= memcmp((const uint8_t *)&u.e + sizeof u.e.size, (const uint8_t *)&full + sizeof full.size, cut - sizeof full.size) == 0;
        for (j = cut; j < sizeof u.b; j++) ok &= u.b[j] == 0xA5;
        memset(&u, 0xA5, sizeof u);
        CHECK_EQ_I(v90m_get_echo(p.a.m, &u.e, sizeof u.b), (int)sizeof full);
        for (j = sizeof full; j < sizeof u.b; j++) ok &= u.b[j] == 0;
        CHECK(ok);
        CHECK_EQ_I(v90m_get_echo(NULL, &full, sizeof full), V90M_EINVAL);
        CHECK_EQ_I(v90m_get_echo(p.a.m, NULL, sizeof full), V90M_EINVAL);
        CHECK_EQ_I(v90m_get_echo(p.a.m, &full, sizeof full.size - 1), V90M_EINVAL);
        printf("  v90m_echo by size: a smaller size its prefix, a larger the rest zeroed: %s\n", ok ? "yes" : "no");
    }
    cp_free(&p);
}

int main(void)
{
    prefix();
    options_field();
    pair("v90", V90M_MOD_V90 | V90M_MOD_V34, V90M_CONN_V90, 3429);
    pair("v90, V90M_OPT_V34_NO_3429 both ends", V90M_MOD_V90 | V90M_MOD_V34 | V90M_OPT_V34_NO_3429, V90M_CONN_V90, 3200);
    pair("v92", V90M_MOD_V90 | V90M_MOD_V92 | V90M_MOD_V34, V90M_CONN_V92, 0);
    client("x2", 0);
    client("k56flex", 1);
    printf("every call: %ld moments, %ld with a member off its getter\n", sc_points, sc_bad);
    CHECK(sc_points > 0); CHECK_EQ_I(sc_bad, 0);
    v34_symrates("v34 symbol rates", 0, 14, 3429, 33600);
    v34_symrates("v34 symbol rates, V90M_OPT_V34_NO_3429", V90M_OPT_V34_NO_3429, 0, 3200, 28800);
    echo_call("echo, v34", V90M_MOD_V34, V90M_CONN_V34);
    echo_call("echo, v90", V90M_MOD_V90 | V90M_MOD_V34, V90M_CONN_V90);
    T_REPORT("getters_compat");
}
