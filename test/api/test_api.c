/* The public API (include/v90modem.h), from the outside: the answering modem
 * comes from libv90modem.a as it is installed (only v90m_* visible); the
 * simulated calling modem and V.14 terminal come from the dev archive. */
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "v90modem.h"
#include "test.h"
/* the simulator's calling modem (dev archive) */
#include "callpeer.h"
#include "x2call.h"
#include "k56call.h"
#include "v34peer.h"

static uint32_t fnv(uint32_t h, const void *p, size_t n)
{
    const uint8_t *b = p; size_t i;
    for (i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}

/* ---- configuration and memory ---- */
static void test_cfg(void)
{
    v90m_cfg c; v90m_t *m; int err = 99;
    static uint8_t buf[1 << 20] __attribute__((aligned(16)));

    /* the version: the library's string, the header's numbers, and the two agree */
    CHECK(strcmp(v90m_version(), "0.8.2") == 0);
    CHECK_EQ_I(V90M_VERSION_MAJOR * 10000 + V90M_VERSION_MINOR * 100 + V90M_VERSION_PATCH, 802);
    {
        char hv[32];
        snprintf(hv, sizeof hv, "%d.%d.%d", V90M_VERSION_MAJOR, V90M_VERSION_MINOR, V90M_VERSION_PATCH);
        CHECK(strcmp(v90m_version(), hv) == 0);
    }

    v90m_cfg_default(&c);
    CHECK_EQ_I(c.role, V90M_ROLE_ANSWER);
    CHECK_EQ_I(c.tx_level, 3000);
    CHECK_EQ_I(c.echo_delay, -1);
    CHECK(c.modulations & V90M_MOD_V90);
    CHECK(!(c.modulations & V90M_MOD_V92));

    c.role = V90M_ROLE_ORIGINATE;               /* the defaults call too (V.90 as the analogue modem) */
    m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    v90m_destroy(m);
    c.modulations |= V90M_MOD_V92;              /* V.92 calls too (C6), with V.90 */
    m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    v90m_destroy(m);
    c.modulations = V90M_MOD_V92 | V90M_MOD_V34;  /* ... but not without it: V.92 is V.90's start-up */
    m = v90m_create(&c, &err);
    CHECK(m == NULL); CHECK_EQ_I(err, V90M_ENOTSUP);
    /* the answering role refuses the same: V.92 without V.90, and nothing offered */
    c.role = V90M_ROLE_ANSWER;
    err = 99; m = v90m_create(&c, &err);
    CHECK(m == NULL); CHECK_EQ_I(err, V90M_ENOTSUP);
    c.modulations = 0;
    err = 99; m = v90m_create(&c, &err);
    CHECK(m == NULL); CHECK_EQ_I(err, V90M_EINVAL);
    /* Bell 103 and Bell 212A: both roles, and not in the defaults */
    v90m_cfg_default(&c);
    CHECK(!(c.modulations & (V90M_MOD_BELL103 | V90M_MOD_BELL212A)));
    CHECK_EQ_I(V90M_CONN_BELL103, 8); CHECK_EQ_I(V90M_CONN_BELL212A, 9);   /* appended: the others stay */
    c.modulations |= V90M_MOD_BELL103 | V90M_MOD_BELL212A;
    m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    v90m_destroy(m);
    c.role = V90M_ROLE_ORIGINATE; c.modulations = V90M_MOD_V21 | V90M_MOD_BELL103;
    m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);            /* Bell calls too */
    v90m_destroy(m);
    c.modulations = V90M_MOD_V22 | V90M_MOD_BELL212A;
    m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    v90m_destroy(m);
    c.modulations = V90M_MOD_BELL103;                       /* Bell alone: no V.8 */
    m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    v90m_destroy(m);
    c.modulations = V90M_MOD_BELL212A;
    m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    v90m_destroy(m);
    v90m_cfg_default(&c); c.role = V90M_ROLE_ORIGINATE;     /* not in the calling defaults either */
    CHECK(!(c.modulations & (V90M_MOD_BELL103 | V90M_MOD_BELL212A)));
    /* x2: with V.34 (either role since 0.8.0), and not in the defaults;
     * its numbers appended to the enums */
    CHECK_EQ_I(V90M_MOD_X2, 0x0100);
    CHECK_EQ_I(V90M_CONN_X2, 10);
    CHECK_EQ_I(V90M_END_X2_FAILED, V90M_END_RETRAIN_FAILED + 1);
    v90m_cfg_default(&c);
    CHECK(!(c.modulations & V90M_MOD_X2));
    c.modulations = V90M_MOD_X2;                            /* alone: x2's upstream is V.34 */
    err = 99; m = v90m_create(&c, &err);
    CHECK(m == NULL); CHECK_EQ_I(err, V90M_ENOTSUP);
    c.modulations = V90M_MOD_X2 | V90M_MOD_V90 | V90M_MOD_V21;
    err = 99; m = v90m_create(&c, &err);
    CHECK(m == NULL); CHECK_EQ_I(err, V90M_ENOTSUP);
    c.modulations = V90M_MOD_X2 | V90M_MOD_V34;             /* calling: x2's client (0.8.0) */
    c.role = V90M_ROLE_ORIGINATE;
    err = 99; m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    v90m_destroy(m);
    c.role = V90M_ROLE_ANSWER;
    err = 99; m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    v90m_destroy(m);
    v90m_cfg_default(&c); c.modulations |= V90M_MOD_X2;
    err = 99; m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    v90m_destroy(m);
    /* K56flex: with V.34 (either role since 0.8.0), not in the defaults;
     * its numbers appended */
    CHECK_EQ_I(V90M_MOD_K56, 0x0200);
    CHECK_EQ_I(V90M_CONN_K56FLEX, V90M_CONN_X2 + 1);
    CHECK_EQ_I(V90M_END_K56_FAILED, V90M_END_X2_FAILED + 1);
    v90m_cfg_default(&c);
    CHECK(!(c.modulations & V90M_MOD_K56));
    c.role = V90M_ROLE_ORIGINATE;
    CHECK(!(c.modulations & V90M_MOD_K56));
    c.role = V90M_ROLE_ANSWER; c.modulations = V90M_MOD_K56;            /* alone: its upstream is V.34 */
    err = 99; m = v90m_create(&c, &err);
    CHECK(m == NULL); CHECK_EQ_I(err, V90M_ENOTSUP);
    c.modulations = V90M_MOD_K56 | V90M_MOD_V90 | V90M_MOD_V21;
    err = 99; m = v90m_create(&c, &err);
    CHECK(m == NULL); CHECK_EQ_I(err, V90M_ENOTSUP);
    c.modulations = V90M_MOD_K56 | V90M_MOD_V34;                        /* calling: its client (0.8.0) */
    c.role = V90M_ROLE_ORIGINATE;
    err = 99; m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    v90m_destroy(m);
    c.role = V90M_ROLE_ANSWER;
    err = 99; m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    v90m_destroy(m);
    v90m_cfg_default(&c); c.modulations |= V90M_MOD_K56 | V90M_MOD_X2;
    err = 99; m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    {
        /* in V.8bis (its CRe): nothing to retrain or clear down */
        uint8_t in[800], out[800];
        v90m_state st;
        memset(in, 0xff, sizeof in);
        CHECK_EQ_I(v90m_process_g711(m, in, out, sizeof in), V90M_OK);
        CHECK_EQ_I(v90m_retrain(m), V90M_ESTATE);
        CHECK_EQ_I(v90m_cleardown(m), V90M_ESTATE);
        v90m_get_state(m, &st);
        CHECK_EQ_I(st.connected, 0); CHECK_EQ_I(st.end, V90M_END_NONE);
    }
    v90m_destroy(m);
    /* HST: answering only, needs no other bit, not in the defaults; its
     * numbers appended */
    CHECK_EQ_I(V90M_MOD_HST, 0x0400);
    CHECK_EQ_I(V90M_CONN_HST, 12);
    CHECK_EQ_I(V90M_CONN_HST, V90M_CONN_K56FLEX + 1);
    CHECK_EQ_I(V90M_END_HST_FAILED, V90M_END_K56_FAILED + 1);
    CHECK(strcmp(v90m_conn_name(V90M_CONN_HST), "HST") == 0);
    v90m_cfg_default(&c);
    CHECK(!(c.modulations & V90M_MOD_HST));
    c.role = V90M_ROLE_ANSWER; c.modulations = V90M_MOD_HST;            /* alone */
    err = 99; m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    v90m_destroy(m);
    c.role = V90M_ROLE_ORIGINATE;                                       /* the calling role has none */
    err = 99; m = v90m_create(&c, &err);
    CHECK(m == NULL); CHECK_EQ_I(err, V90M_ENOTSUP);
    c.modulations = V90M_MOD_HST | V90M_MOD_V22 | V90M_MOD_V21;
    err = 99; m = v90m_create(&c, &err);
    CHECK(m == NULL); CHECK_EQ_I(err, V90M_ENOTSUP);
    v90m_cfg_default(&c); c.role = V90M_ROLE_ORIGINATE;
    CHECK(!(c.modulations & V90M_MOD_HST));
    v90m_cfg_default(&c); c.modulations |= V90M_MOD_HST;
    err = 99; m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    v90m_destroy(m);
    c.role = V90M_ROLE_ANSWER; c.modulations = 0x1000;
    m = v90m_create(&c, &err);
    CHECK(m == NULL); CHECK_EQ_I(err, V90M_EINVAL);
    c.role = V90M_ROLE_ANSWER; c.modulations = 0x8000;
    m = v90m_create(&c, &err);
    CHECK(m == NULL); CHECK_EQ_I(err, V90M_EINVAL);
    v90m_cfg_default(&c); c.max_tx_code = 32;
    CHECK(v90m_create(&c, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);

    v90m_cfg_default(&c);
    m = v90m_create(&c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    c.role = V90M_ROLE_ORIGINATE;
    CHECK_EQ_I(v90m_reset(m, &c), V90M_OK);
    c.modulations |= V90M_MOD_V92;
    CHECK_EQ_I(v90m_reset(m, &c), V90M_OK);
    c.modulations = V90M_MOD_V92 | V90M_MOD_V22;
    CHECK_EQ_I(v90m_reset(m, &c), V90M_ENOTSUP);
    v90m_destroy(m);

    /* in memory of the caller's */
    v90m_cfg_default(&c);
    CHECK(v90m_mem_size() <= sizeof buf);
    CHECK(v90m_init(buf, v90m_mem_size() - 1, &c, &err) == NULL); CHECK_EQ_I(err, V90M_ENOMEM);
    CHECK(v90m_init(buf + 1, sizeof buf - 1, &c, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
    m = v90m_init(buf, sizeof buf, &c, &err);
    CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
    v90m_destroy(m);                            /* not ours to free: does nothing */

    /* the bounds of the header, and memory full of rubbish */
    CHECK(v90m_mem_size() <= V90M_MEM_SIZE);
    {
        /* pinned: what v90d sizes its buffers by. The answerer's state sets
         * it (K56flex's lives in its union); the caller's engines share
         * memory since 0.6.0, at least 12000 octets less than 0.5.0's until
         * 0.9.0, whose link supervisor (#23 stage 1: its measurements and
         * decision records, 616) leaves 11500 at least.
         * Pinned on x86-64 and 32-bit ARM only; elsewhere both checks hold
         * by construction (no pin), so that every target prints the same
         * count of checks */
#if defined(__x86_64__)
        size_t expect = 107184, was = 118824;
#elif defined(__arm__)
        /* 0.8.0 (F15): ARMv5 uClibc and ARMv7 musl under qemu, CI's armv7hf */
        size_t expect = 106872, was = 118512;
#else
        size_t expect = v90m_mem_size(), was = expect + 11500;
#endif
        CHECK_EQ_I((int)v90m_mem_size(), (int)expect);   /* (prints the size on a mismatch) */
        CHECK(v90m_mem_size() <= was - 11500);
    }
    /* the public structs whose size the header promises to keep (API-T1),
     * pinned by the widths of their types, not by the CPU: v90m_cfg holds
     * pointers (60 with 32-bit ones, 80 with 64-bit), v90m_ec_status size_t
     * and unsigned long counters (208 with both of 32 bits, 296 with both of
     * 64; LLP64, as Win64, 224 by its layout, not run). The rest are the
     * same everywhere */
    CHECK_EQ_I(sizeof(v90m_state), 36); CHECK_EQ_I(sizeof(v90m_stats), 36);
    CHECK_EQ_I(sizeof(v90m_diag), 20); CHECK_EQ_I(sizeof(v90m_v34_cap), 12);
    CHECK_EQ_I(sizeof(v90m_restarts), 32); CHECK_EQ_I(sizeof(v90m_k56), 36);
    CHECK_EQ_I(sizeof(v90m_data_end), 48); CHECK_EQ_I(sizeof(v90m_negotiation), 28);
    CHECK_EQ_I(sizeof(v90m_qc), 40);
#if UINTPTR_MAX == 0xFFFFFFFFu
    CHECK_EQ_I(sizeof(v90m_cfg), 64);
#else
    CHECK_EQ_I(sizeof(v90m_cfg), 88);
#endif
    CHECK_EQ_I(sizeof(v90m_ec_cfg), 136);
    /* v90m_phase2_t (0.9.0): size_t, then 32-bit members only (v90m_info0
     * 36, v90m_p2_rate 12), reserved0 last so that no tail padding hides
     * an appended member: 276 after a 32-bit size_t, 280 after a 64-bit
     * one, both without padding */
    CHECK_EQ_I(sizeof(v90m_info0), 36); CHECK_EQ_I(sizeof(v90m_p2_rate), 12);
    CHECK_EQ_I(offsetof(v90m_phase2_t, mode), sizeof(size_t));
    CHECK_EQ_I(offsetof(v90m_phase2_t, cp_down_bps), sizeof(size_t) + 264);
    CHECK_EQ_I(sizeof(v90m_phase2_t), offsetof(v90m_phase2_t, reserved0) + 4);
#if SIZE_MAX == 0xFFFFFFFFu
    CHECK_EQ_I(sizeof(v90m_phase2_t), 276);
#else
    CHECK_EQ_I(sizeof(v90m_phase2_t), 280);
#endif
    /* (0.9.0: peer_busy appended, 4 octets and the padding to an 8-octet member) */
#if ULONG_MAX == 0xFFFFFFFFu && SIZE_MAX == 0xFFFFFFFFu
    CHECK_EQ_I(sizeof(v90m_ec_status), 212);
#elif ULONG_MAX == 0xFFFFFFFFu
    CHECK_EQ_I(sizeof(v90m_ec_status), 232);
#else
    CHECK_EQ_I(sizeof(v90m_ec_status), 304);
#endif
    CHECK(v90m_ec_mem_size() <= V90M_EC_MEM_SIZE);
    CHECK(v90m_async_mem_size() <= V90M_ASYNC_MEM_SIZE);
    {
        static union { v90m_align a; uint8_t b[V90M_MEM_SIZE]; } junk;
        v90m_state st;
        memset(junk.b, 0xA5, sizeof junk.b);
        m = v90m_init(junk.b, sizeof junk.b, &c, &err);
        CHECK(m != NULL);
        v90m_get_state(m, &st);
        CHECK_EQ_I(st.connected, 0); CHECK_EQ_I(st.modulation, V90M_CONN_NONE); CHECK_EQ_I(st.end, V90M_END_NONE);
    }
}

/* ---- G.711 at the Table 1 scale ---- */
/* ---- the error returns the header documents, each role, without a call ---- */
static void test_errors(void)
{
    static union { v90m_align a; uint8_t b[V90M_MEM_SIZE + 16]; } mem;
    static union { v90m_align a; uint8_t b[V90M_EC_MEM_SIZE + 16]; } ecmem;
    static union { v90m_align a; uint8_t b[V90M_ASYNC_MEM_SIZE + 16]; } amem;
    v90m_cfg c, bad; v90m_t *m; v90m_ec_cfg ec; v90m_ec_t *e; v90m_async_t *a;
    v90m_state st; v90m_stats sx; int err, role, opt, len;
    uint8_t cw[4] = { 0xFF, 0xFF, 0xFF, 0xFF }; int16_t lin[4] = { 0, 0, 0, 0 };

    err = 99; CHECK(v90m_create(NULL, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
    err = 99; v90m_cfg_default(&c); CHECK(v90m_init(NULL, sizeof mem, &c, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
    err = 99; CHECK(v90m_init(mem.b, sizeof mem.b, NULL, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
    for (role = 0; role < 2; role++) {
        v90m_cfg_default(&c); c.role = role ? V90M_ROLE_ORIGINATE : V90M_ROLE_ANSWER;
        /* each value out of range: V90M_EINVAL */
        bad = c; bad.role = (v90m_role)7;  CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.tx_level = -1;        CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.max_tx_code = -1;     CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.max_down_bps = -1;    CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.max_up_bps = -1;      CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.echo_delay = -2;      CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.modulations |= 0x1000; CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);   /* 0x100 is x2, 0x200 K56flex, 0x400 HST, 0x800 V.23 now */
        /* the V.34 transmit cap (opt-in): an option bit, not a modulation */
        bad = c; bad.modulations = V90M_OPT_V34_TX_CAP; CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.modulations |= V90M_OPT_V34_TX_CAP;
        m = v90m_create(&bad, &err); CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK); v90m_destroy(m);
        bad.role = V90M_ROLE_ORIGINATE; bad.modulations = V90M_MOD_V34 | V90M_OPT_V34_TX_CAP;     /* calling: ignored */
        m = v90m_create(&bad, &err); CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK); v90m_destroy(m);
        /* the K56flex version options (0.7.2): option bits too; calling: ignored;
         * the next bit up is nothing */
        CHECK_EQ_I(V90M_OPT_K56_V2_ONLY, 0x20000); CHECK_EQ_I(V90M_OPT_K56_V1, 0x40000);
        bad = c; bad.modulations = V90M_OPT_K56_V2_ONLY | V90M_OPT_K56_V1; CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.role = V90M_ROLE_ANSWER; bad.modulations |= V90M_MOD_K56 | V90M_MOD_V34 | V90M_OPT_K56_V2_ONLY | V90M_OPT_K56_V1;
        m = v90m_create(&bad, &err); CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK); v90m_destroy(m);
        bad.role = V90M_ROLE_ORIGINATE; bad.modulations = V90M_MOD_V34 | V90M_OPT_K56_V2_ONLY | V90M_OPT_K56_V1;
        m = v90m_create(&bad, &err); CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK); v90m_destroy(m);
        /* 0x80000 is V90M_OPT_HST_XID (0.8.0), 0x100000 NO_QC, 0x200000
         * NEG_EVENTS, 0x400000 to 0x10000000 0.8.0's x2 and K56flex options
         * (0x10000000 V90M_OPT_K56_58_60), 0x20000000 and 0x40000000 V.23's,
         * 0x80000000 V90M_OPT_V34_NO_3429 (0.8.0 F19): every bit from 16 up is
         * an option; 0x1000 to 0x8000, above the modulations, are nothing */
        CHECK_EQ_I(V90M_OPT_HST_XID, 0x80000);
        CHECK_EQ_I(V90M_OPT_V34_NO_3429, 0x80000000u);
        bad = c; bad.modulations |= 0x1000u; CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.modulations |= 0x8000u; CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.modulations |= V90M_OPT_V34_NO_3429; m = v90m_create(&bad, &err); CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK); v90m_destroy(m);
        /* V90M_OPT_K56_ALAW (0.8.0, spec K7): taken by an A-law answerer */
        if (c.role == V90M_ROLE_ANSWER) {
            v90m_t *k;
            bad = c; bad.modulations |= V90M_MOD_K56 | V90M_OPT_K56_ALAW; bad.alaw = 1;
            k = v90m_create(&bad, &err); CHECK(k != NULL); CHECK_EQ_I(err, V90M_OK); v90m_destroy(k);
        }
        /* k56_shift (0.8.0, spec K2): 0 .. 23 */
        bad = c; bad.k56_shift = -1;       CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.k56_shift = 24;       CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        {
            v90m_t *k;
            bad = c; bad.k56_shift = 0;    k = v90m_create(&bad, &err); CHECK(k != NULL); CHECK_EQ_I(err, V90M_OK); v90m_destroy(k);
            bad = c; bad.k56_shift = 23;   k = v90m_create(&bad, &err); CHECK(k != NULL); CHECK_EQ_I(err, V90M_OK); v90m_destroy(k);
        }

        m = v90m_init(mem.b, sizeof mem.b, &c, &err);
        CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
        if (!m) continue;
        /* v90m_reset: the same checks as create, and the modem kept as it was */
        bad = c; bad.tx_level = -1;
        CHECK_EQ_I(v90m_reset(m, &bad), V90M_EINVAL);
        CHECK_EQ_I(v90m_reset(m, NULL), V90M_EINVAL);
        /* the block calls */
        CHECK_EQ_I(v90m_process_g711(NULL, cw, cw, 4), V90M_EINVAL);
        CHECK_EQ_I(v90m_process_g711(m, NULL, cw, 4), V90M_EINVAL);
        CHECK_EQ_I(v90m_process_lin_rx(m, lin, NULL, 4), V90M_EINVAL);
        CHECK_EQ_I(v90m_process_linear(m, NULL, lin, 4), V90M_EINVAL);
        CHECK_EQ_I(v90m_process_linear(m, NULL, NULL, 0), V90M_OK);
        CHECK_EQ_I(v90m_process_g711(m, cw, cw, 4), V90M_OK);
        /* nothing to retrain or clear down before data mode */
        CHECK_EQ_I(v90m_retrain(m), V90M_ESTATE);
        CHECK_EQ_I(v90m_cleardown(m), V90M_ESTATE);
        /* before a connection: the stats say "none" */
        v90m_get_state(m, &st);
        CHECK_EQ_I(st.connected, 0); CHECK_EQ_I(st.odp_bypass, 0); CHECK_EQ_I(st.end, V90M_END_NONE);
        v90m_get_stats(m, &sx);
        CHECK_EQ_I(sx.snr_db10, -1); CHECK_EQ_I(sx.rtd, -1); CHECK_EQ_I(sx.echo_delay, -1);
        CHECK_EQ_I(sx.retrains, 0); CHECK_EQ_I(sx.renegotiations, 0); CHECK_EQ_I(sx.reversals, 0);
        { v90m_v34_cap vc; memset(&vc, 0x55, sizeof vc); v90m_get_v34_cap(m, &vc);
          CHECK_EQ_I(vc.proj_bps, 0); CHECK_EQ_I(vc.ask_bps, 0); CHECK_EQ_I(vc.capped, 0);
          memset(&vc, 0x55, sizeof vc); v90m_get_v34_cap(NULL, &vc);   /* NULL: nothing */
          CHECK_EQ_I(vc.proj_bps, 0x55555555); v90m_get_v34_cap(m, NULL); }
        v90m_destroy(m);
    }
    v90m_destroy(NULL);

    /* V.42 */
    v90m_ec_cfg_default(&ec, 1);
    err = 99; CHECK(v90m_ec_create(NULL, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
    err = 99; CHECK(v90m_ec_init(ecmem.b + 1, sizeof ecmem.b - 1, &ec, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
    err = 99; CHECK(v90m_ec_init(ecmem.b, v90m_ec_mem_size() - 1, &ec, &err) == NULL); CHECK_EQ_I(err, V90M_ENOMEM);
    e = v90m_ec_init(ecmem.b, sizeof ecmem.b, &ec, &err);
    CHECK(e != NULL); CHECK_EQ_I(err, V90M_OK);
    if (e) {
        CHECK_EQ_I(v90m_ec_reset(e, NULL), V90M_EINVAL);
        CHECK_EQ_I(v90m_ec_reset(e, &ec), V90M_OK);
        /* no break before error control is up; none received */
        CHECK_EQ_I(v90m_ec_send_break(e, V90M_BRK_DESTRUCTIVE_EXPEDITED, 10), V90M_ESTATE);
        CHECK_EQ_I(v90m_ec_get_break(e, &opt, &len), 0);
        v90m_ec_destroy(e);
    }
    v90m_ec_destroy(NULL);

    /* start-stop */
    err = 99; CHECK(v90m_async_init(NULL, sizeof amem.b, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
    err = 99; CHECK(v90m_async_init(amem.b + 1, sizeof amem.b - 1, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
    err = 99; CHECK(v90m_async_init(amem.b, v90m_async_mem_size() - 1, &err) == NULL); CHECK_EQ_I(err, V90M_ENOMEM);
    a = v90m_async_init(amem.b, sizeof amem.b, &err);
    CHECK(a != NULL); CHECK_EQ_I(err, V90M_OK);
    if (a) {
        /* a NULL buffer with a length: nothing moved */
        CHECK(v90m_async_write(a, NULL, 4) == 0); CHECK(v90m_async_tx_pending(a) == 0);
        CHECK(v90m_async_read(a, NULL, 4) == 0);
    }
    v90m_async_destroy(a);
    v90m_async_destroy(NULL);
}

static void test_g711(void)
{
    int law, c, bad = 0;
    for (law = 0; law < 2; law++)
        for (c = 0; c < 256; c++) {
            int16_t v = v90m_g711_decode(law, (uint8_t)c);
            uint8_t back = v90m_g711_encode(law, v);
            /* both zero codewords decode to 0 */
            if (back != c && v90m_g711_decode(law, back) != v) bad++;
        }
    CHECK_EQ_I(bad, 0);
    CHECK_EQ_I(v90m_g711_decode(0, 0xFF), 0);
    CHECK(v90m_g711_decode(0, 0x80) > 30000);
    CHECK(v90m_g711_decode(0, 0x00) < -30000);
}

/* ---- a V.22bis call: the library answers, the simulator calls ---- */
typedef struct {
    v90m_t *m; v90m_async_t *a; callpeer_t c;
    int ev[8]; int n_ev;
    uint32_t hash;
} call_t;

static void on_event(void *user, v90m_event ev)
{
    call_t *k = user;
    if (k->n_ev < 8) k->ev[k->n_ev] = (int)ev;
    k->n_ev++;
}

static int async_get(void *u) { call_t *k = u; return v90m_async_getbit(k->a); }
static void async_put(void *u, int b) { call_t *k = u; v90m_async_putbit(k->a, b); }

static void call_init(call_t *k)
{
    v90m_cfg c; int err;
    memset(k, 0, sizeof *k);
    k->a = v90m_async_create(&err);
    v90m_cfg_default(&c);
    c.modulations = V90M_MOD_V22 | V90M_MOD_V21;
    c.getbit = async_get; c.putbit = async_put; c.on_event = on_event; c.user = k;
    k->m = v90m_create(&c, &err);
    callpeer_init(&k->c, 1, V8_MOD_V22 | V8_MOD_V21, 1, 3000);
    k->hash = 2166136261u;
}

/* n samples, the answerer's block size `blk` */
static void call_run(call_t *k, int16_t *line, int n, int blk)
{
    int16_t rx[160], tx[160]; int i, done = 0;
    while (done < n) {
        int b = n - done < blk ? n - done : blk;
        for (i = 0; i < b; i++) rx[i] = callpeer_tick(&k->c, line[done + i]);
        v90m_process_linear(k->m, rx, tx, (size_t)b);
        for (i = 0; i < b; i++) line[done + i] = tx[i];
        k->hash = fnv(k->hash, tx, sizeof tx[0] * (size_t)b);
        done += b;
    }
}

static void test_call(void)
{
    static call_t k1, k2;
    int16_t l1[80], l2[80];
    v90m_state st; v90m_stats sx;
    char got[64]; size_t ng = 0;
    int f, sent = 0;

    memset(l1, 0, sizeof l1); memset(l2, 0, sizeof l2);
    /* two modems in one process, side by side; the second one is run in
     * blocks of 1 sample, the first in blocks of 80: the same call must
     * come out of both */
    call_init(&k1); call_init(&k2);
    for (f = 0; f < 100 * 12; f++) {
        call_run(&k1, l1, 80, 80);
        call_run(&k2, l2, 80, 1);
        if (k1.c.connected && !sent && f > 600) {
            v14_write(&k1.c.dte, (const uint8_t *)"hello", 5);
            sent = 1;
        }
        {
            uint8_t b[16]; size_t r = v90m_async_read(k1.a, b, sizeof b);
            if (r && ng + r < sizeof got) { memcpy(got + ng, b, r); ng += r; }
        }
    }
    got[ng] = 0;
    v90m_get_state(k1.m, &st);
    CHECK_EQ_I(st.connected, 1);
    CHECK_EQ_I(st.modulation, V90M_CONN_V22BIS);
    CHECK_EQ_I(st.tx_bps, 2400); CHECK_EQ_I(st.rx_bps, 2400);
    CHECK_EQ_I(st.used_v8, 1);
    CHECK_EQ_I(st.end, V90M_END_NONE);
    CHECK_EQ_I(st.moving, 1);
    CHECK(strcmp(got, "hello") == 0);
    CHECK(k1.n_ev >= 2);
    CHECK_EQ_I(k1.ev[0], V90M_EV_CONNECTED);
    CHECK_EQ_I(k1.ev[1], V90M_EV_DATA_MOVING);
    v90m_get_stats(k1.m, &sx);
    CHECK_EQ_I(sx.modulation, V90M_CONN_V22BIS);
    CHECK_EQ_I(sx.retrains, 0);
    CHECK(sx.snr_db10 > 200);
    /* the second call: same events, and the same samples on the line up to
     * the moment the first one was handed data */
    v90m_get_state(k2.m, &st);
    CHECK_EQ_I(st.connected, 1);
    CHECK_EQ_I(st.modulation, V90M_CONN_V22BIS);
    CHECK_EQ_I(k2.ev[0], V90M_EV_CONNECTED);
    /* data was only handed to the caller's terminal: the answerers must
     * have sent the same samples */
    CHECK_EQ_I(k2.hash, k1.hash);
    printf("  V.22bis through the API: %d events; the answerers in blocks of 80 and of 1 sent %s samples\n",
           k1.n_ev, k1.hash == k2.hash ? "the same" : "different");

    /* a new call on the same memory */
    {
        v90m_cfg c; v90m_cfg_default(&c);
        c.modulations = V90M_MOD_V22 | V90M_MOD_V21;
        CHECK_EQ_I(v90m_reset(k2.m, &c), V90M_OK);
        v90m_get_state(k2.m, &st);
        CHECK_EQ_I(st.connected, 0); CHECK_EQ_I(st.modulation, V90M_CONN_NONE);
    }
    v90m_destroy(k1.m); v90m_destroy(k2.m);
    v90m_async_destroy(k1.a); v90m_async_destroy(k2.a);
}

/* block size alone: the same call cut into blocks of 1, 7 and 160 */
static void test_blocks(void)
{
    static call_t k[3];
    static const int blk[3] = { 1, 7, 160 };
    int16_t line[3][160];
    int j, f;
    for (j = 0; j < 3; j++) { call_init(&k[j]); memset(line[j], 0, sizeof line[j]); }
    for (f = 0; f < 50 * 8; f++)
        for (j = 0; j < 3; j++) call_run(&k[j], line[j], 160, blk[j]);
    CHECK(k[0].c.connected);
    CHECK_EQ_I(k[1].hash, k[0].hash);
    CHECK_EQ_I(k[2].hash, k[0].hash);
    for (j = 0; j < 3; j++) { v90m_destroy(k[j].m); v90m_async_destroy(k[j].a); }
}

/* ---- V.42 alone: two endpoints wired bit to bit ---- */
static void test_ec(void)
{
    v90m_ec_cfg co, ca; v90m_ec_t *o, *a; v90m_ec_status st;
    static uint8_t mem[1 << 18] __attribute__((aligned(16)));
    uint8_t buf[600], got[600]; size_t ng = 0;
    int i, ms, err;

    v90m_ec_cfg_default(&co, 1);
    v90m_ec_cfg_default(&ca, 0);
    CHECK_EQ_I(co.originator, 1); CHECK_EQ_I(ca.originator, 0);
    o = v90m_ec_create(&co, &err); CHECK(o != NULL);
    CHECK(v90m_ec_mem_size() <= sizeof mem);
    a = v90m_ec_init(mem, sizeof mem, &ca, &err); CHECK(a != NULL);
    for (i = 0; i < (int)sizeof buf; i++) buf[i] = (uint8_t)(i * 7);
    for (ms = 0; ms < 6000; ms++) {
        int b;
        for (b = 0; b < 24; b++) {              /* 24000 bit/s both ways */
            v90m_ec_rx_bit(a, v90m_ec_tx_bit(o));
            v90m_ec_rx_bit(o, v90m_ec_tx_bit(a));
        }
        v90m_ec_tick(o, 1); v90m_ec_tick(a, 1);
        if (ms == 2000) CHECK_EQ_I(v90m_ec_write(o, buf, sizeof buf), sizeof buf);
        ng += v90m_ec_read(a, got + ng, sizeof got - ng);
    }
    CHECK_EQ_I(v90m_ec_state(o), V90M_EC_CONNECTED);
    CHECK_EQ_I(v90m_ec_state(a), V90M_EC_CONNECTED);
    CHECK_EQ_I(ng, sizeof buf);
    CHECK(memcmp(got, buf, sizeof buf) == 0);
    CHECK(v90m_ec_tx_idle(o));
    /* NULL buffers with a length, and get_break's NULL pointers: nothing
     * moved, the octets and the break kept for the next call */
    {
        int opt = -1, len = -1;
        CHECK(v90m_ec_write(o, NULL, 4) == 0);
        CHECK(v90m_ec_write(o, buf, 4) == 4);
        CHECK_EQ_I(v90m_ec_send_break(o, V90M_BRK_NONDESTRUCTIVE_INSEQ, 7), V90M_OK);
        for (ms = 0; ms < 500; ms++) {
            int b;
            for (b = 0; b < 24; b++) { v90m_ec_rx_bit(a, v90m_ec_tx_bit(o)); v90m_ec_rx_bit(o, v90m_ec_tx_bit(a)); }
            v90m_ec_tick(o, 1); v90m_ec_tick(a, 1);
        }
        CHECK(v90m_ec_read_avail(a) == 4);
        CHECK(v90m_ec_read(a, NULL, 4) == 0);
        CHECK(v90m_ec_read_avail(a) == 4);
        CHECK(v90m_ec_read(a, got, 4) == 4 && memcmp(got, buf, 4) == 0);
        CHECK_EQ_I(v90m_ec_get_break(a, NULL, &len), 0);
        CHECK_EQ_I(v90m_ec_get_break(a, &opt, NULL), 0);
        CHECK_EQ_I(v90m_ec_get_break(a, NULL, NULL), 0);
        CHECK_EQ_I(v90m_ec_get_break(a, &opt, &len), 1);
        CHECK_EQ_I(opt, V90M_BRK_NONDESTRUCTIVE_INSEQ); CHECK_EQ_I(len, 7);
    }
    v90m_ec_get_status(a, &st);
    CHECK_EQ_I(st.state, V90M_EC_CONNECTED);
    CHECK(st.rx_i >= 1);
    CHECK_EQ_I(st.comp_alg, V90M_EC_COMP_V44);   /* both ends offer V.44 by default */
    v90m_ec_release(o);
    for (ms = 0; ms < 3000; ms++) {
        int b;
        for (b = 0; b < 24; b++) { v90m_ec_rx_bit(a, v90m_ec_tx_bit(o)); v90m_ec_rx_bit(o, v90m_ec_tx_bit(a)); }
        v90m_ec_tick(o, 1); v90m_ec_tick(a, 1);
    }
    v90m_ec_get_status(a, &st);
    CHECK_EQ_I(st.state, V90M_EC_DISCONNECTED);
    CHECK_EQ_I(st.reason, V90M_EC_R_PEER_DISC);
    v90m_ec_destroy(o); v90m_ec_destroy(a);
}

/* v90m_ec_abort: stopped at once in every state, the state says so */
static void test_ec_abort(void)
{
    v90m_ec_cfg co, ca; v90m_ec_t *e, *o, *a; v90m_ec_status st;
    uint8_t b[1] = { 'x' };
    int i, ms, err;

    /* detection: no start-stop mode when T400 runs out */
    v90m_ec_cfg_default(&ca, 0);
    e = v90m_ec_create(&ca, &err); CHECK(e != NULL);
    v90m_ec_abort(e);
    CHECK_EQ_I(v90m_ec_state(e), V90M_EC_DISCONNECTED);
    for (i = 0; i < 1000; i++) v90m_ec_tick(e, 1);
    CHECK_EQ_I(v90m_ec_state(e), V90M_EC_DISCONNECTED);
    /* start-stop mode */
    CHECK_EQ_I(v90m_ec_reset(e, &ca), V90M_OK);
    for (i = 0; i < 1000; i++) v90m_ec_tick(e, 1);
    CHECK_EQ_I(v90m_ec_state(e), V90M_EC_ASYNC);
    v90m_ec_abort(e);
    CHECK_EQ_I(v90m_ec_state(e), V90M_EC_DISCONNECTED);
    CHECK_EQ_I(v90m_ec_write(e, b, 1), 0);
    v90m_ec_get_status(e, &st);
    CHECK_EQ_I(st.reason, V90M_EC_R_LOCAL);
    v90m_ec_destroy(e);

    /* connected: no call needed before the state shows it */
    v90m_ec_cfg_default(&co, 1);
    o = v90m_ec_create(&co, &err); a = v90m_ec_create(&ca, &err);
    CHECK(o != NULL && a != NULL);
    for (ms = 0; ms < 2000; ms++) {
        int k;
        for (k = 0; k < 24; k++) { v90m_ec_rx_bit(a, v90m_ec_tx_bit(o)); v90m_ec_rx_bit(o, v90m_ec_tx_bit(a)); }
        v90m_ec_tick(o, 1); v90m_ec_tick(a, 1);
    }
    CHECK_EQ_I(v90m_ec_state(a), V90M_EC_CONNECTED);
    v90m_ec_abort(a);
    CHECK_EQ_I(v90m_ec_state(a), V90M_EC_DISCONNECTED);
    v90m_ec_get_status(a, &st);
    CHECK_EQ_I(st.reason, V90M_EC_R_LOCAL);
    v90m_ec_destroy(o); v90m_ec_destroy(a);
}

/* ---- the calling role: an API caller and an API answerer back to back ---- */
typedef struct { v90m_t *m; v90m_async_t *a; int ev[8]; int n_ev; } end_t;
static void end_event(void *u, v90m_event ev) { end_t *e = u; if (e->n_ev < 8) e->ev[e->n_ev] = (int)ev; e->n_ev++; }
static int end_get(void *u) { return v90m_async_getbit(((end_t *)u)->a); }
static void end_put(void *u, int b) { v90m_async_putbit(((end_t *)u)->a, b); }

static void end_init(end_t *e, v90m_role role, unsigned mods)
{
    v90m_cfg c; int err;
    memset(e, 0, sizeof *e);
    e->a = v90m_async_create(&err);
    v90m_cfg_default(&c);
    c.role = role; c.modulations = mods;
    c.getbit = end_get; c.putbit = end_put; c.on_event = end_event; c.user = e;
    e->m = v90m_create(&c, &err);
    CHECK(e->m != NULL);
}

#define V90M_MOD_ALL_DEFAULT (V90M_MOD_V21 | V90M_MOD_V22 | V90M_MOD_V32BIS | V90M_MOD_V34 | V90M_MOD_V90)

static void test_originate(void)
{
    static end_t cl, an;
    v90m_cfg c; v90m_state sc, sa; int err, k;
    int16_t c_rx = 0, a_rx = 0;
    char got_c[64], got_a[64]; size_t nc = 0, na = 0;
    v90m_stats g1 = {0}, g2 = {0};               /* SNR and round trip in data mode, to compare after the end */

    /* what the calling side can do: V.92 with V.90 */
    v90m_cfg_default(&c); c.role = V90M_ROLE_ORIGINATE;
    {
        v90m_t *m = v90m_create(&c, &err);                                      /* V.90 among the defaults calls now */
        CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
        v90m_destroy(m);
    }
    c.modulations = V90M_MOD_V34 | V90M_MOD_V22;
    {
        v90m_t *m = v90m_create(&c, &err);                                      /* V.34 calls now */
        CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
        v90m_destroy(m);
    }
    c.modulations = V90M_MOD_V34 | V90M_MOD_V90;
    {
        v90m_t *m = v90m_create(&c, &err);                                      /* V.90 calls now */
        CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
        v90m_destroy(m);
    }
    c.modulations = V90M_MOD_V34 | V90M_MOD_V90 | V90M_MOD_V92;
    {
        v90m_t *m = v90m_create(&c, &err);                                      /* V.92 calls now */
        CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK);
        v90m_destroy(m);
    }
    c.modulations = 0;
    CHECK(v90m_create(&c, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);

    end_init(&cl, V90M_ROLE_ORIGINATE, V90M_MOD_V22 | V90M_MOD_V21);
    end_init(&an, V90M_ROLE_ANSWER, V90M_MOD_V22 | V90M_MOD_V21);
    for (k = 0; k < 8000 * 10; k++) {
        int16_t c_tx, a_tx;
        v90m_process_linear(cl.m, &c_rx, &c_tx, 1);
        v90m_process_linear(an.m, &a_rx, &a_tx, 1);
        a_rx = c_tx; c_rx = a_tx;                      /* a 4-wire line, one sample each way */
        if (k == 8000 * 6) {
            v90m_async_write(cl.a, (const uint8_t *)"from the caller", 15);
            v90m_async_write(an.a, (const uint8_t *)"from the answerer", 17);
        }
        nc += v90m_async_read(cl.a, (uint8_t *)got_c + nc, sizeof got_c - 1 - nc);
        na += v90m_async_read(an.a, (uint8_t *)got_a + na, sizeof got_a - 1 - na);
    }
    got_c[nc] = 0; got_a[na] = 0;
    v90m_get_state(cl.m, &sc); v90m_get_state(an.m, &sa);
    printf("  API caller to API answerer: caller %d %s %d bit/s (V.8 %d), answerer %d %s; caller got \"%s\", answerer got \"%s\"\n",
           sc.connected, sc.modulation == V90M_CONN_V22BIS ? "V.22bis" : "?", sc.tx_bps, sc.used_v8,
           sa.connected, sa.modulation == V90M_CONN_V22BIS ? "V.22bis" : "?", got_c, got_a);
    CHECK_EQ_I(sc.connected, 1); CHECK_EQ_I(sc.modulation, V90M_CONN_V22BIS); CHECK_EQ_I(sc.tx_bps, 2400);
    CHECK_EQ_I(sc.used_v8, 1); CHECK_EQ_I(sc.moving, 1);
    CHECK_EQ_I(sa.connected, 1); CHECK_EQ_I(sa.modulation, V90M_CONN_V22BIS);
    CHECK(strcmp(got_c, "from the answerer") == 0);
    CHECK(strcmp(got_a, "from the caller") == 0);
    CHECK_EQ_I(cl.ev[0], V90M_EV_CONNECTED);
    CHECK_EQ_I(v90m_retrain(cl.m), V90M_OK);           /* V.22bis at 2400: the caller may retrain */
    CHECK_EQ_I(v90m_cleardown(cl.m), V90M_ESTATE);     /* V.22bis has no cleardown */
    v90m_destroy(cl.m); v90m_destroy(an.m); v90m_async_destroy(cl.a); v90m_async_destroy(an.a);

    /* V.32bis: an API caller and an API answerer (its default modulations) back to back */
    v90m_cfg_default(&c); c.role = V90M_ROLE_ORIGINATE;
    c.modulations = V90M_MOD_V92 | V90M_MOD_V32BIS;
    CHECK(v90m_create(&c, &err) == NULL); CHECK_EQ_I(err, V90M_ENOTSUP);
    end_init(&cl, V90M_ROLE_ORIGINATE, V90M_MOD_V32BIS | V90M_MOD_V22);
    end_init(&an, V90M_ROLE_ANSWER, V90M_MOD_ALL_DEFAULT);
    nc = na = 0;
    if (cl.m && an.m) {
        int stopped = 0, moving_again = 0, k_rt = -1;
        v90m_stats st;
        for (k = 0; k < 8000 * 30; k++) {
            int16_t c_tx, a_tx;
            v90m_process_linear(cl.m, &c_rx, &c_tx, 1);
            v90m_process_linear(an.m, &a_rx, &a_tx, 1);
            a_rx = c_tx; c_rx = a_tx;
            v90m_get_state(cl.m, &sc);
            if (k_rt < 0 && sc.connected && sc.moving && k % 8000 == 0) {
                v90m_async_write(cl.a, (const uint8_t *)"from the caller", 15);
                v90m_async_write(an.a, (const uint8_t *)"from the answerer", 17);
                k_rt = k + 8000 * 2;
            }
            if (k == k_rt) {
                got_c[nc] = 0; got_a[na] = 0;
                v90m_get_state(an.m, &sa);
                v90m_get_stats(cl.m, &st);
                printf("  V.32bis: caller %d %s %d/%d bit/s (V.8 %d), answerer %d %s; SNR %.1f dB, round trip %d samples; caller got \"%s\", answerer got \"%s\"\n",
                       sc.connected, sc.modulation == V90M_CONN_V32BIS ? "V.32bis" : "?", sc.tx_bps, sc.rx_bps, sc.used_v8,
                       sa.connected, sa.modulation == V90M_CONN_V32BIS ? "V.32bis" : "?", st.snr_db10 / 10.0, st.rtd, got_c, got_a);
                CHECK_EQ_I(sc.modulation, V90M_CONN_V32BIS); CHECK_EQ_I(sc.tx_bps, 14400); CHECK_EQ_I(sc.rx_bps, 14400);
                CHECK_EQ_I(sc.used_v8, 1); CHECK_EQ_I(sc.moving, 1);
                CHECK_EQ_I(sa.connected, 1); CHECK_EQ_I(sa.modulation, V90M_CONN_V32BIS);
                CHECK(strcmp(got_c, "from the answerer") == 0);
                CHECK(strcmp(got_a, "from the caller") == 0);
                CHECK(st.snr_db10 > 300); CHECK(st.rtd >= 0 && st.rtd < 40); CHECK_EQ_I(st.retrains, 0);
                { v90m_v34_cap vc; v90m_get_v34_cap(an.m, &vc);     /* not V.34: none */
                  CHECK_EQ_I(vc.proj_bps, 0); CHECK_EQ_I(vc.ask_bps, 0); CHECK_EQ_I(vc.capped, 0); }
                CHECK_EQ_I(cl.ev[0], V90M_EV_CONNECTED);
                CHECK_EQ_I(v90m_cleardown(cl.m), V90M_ESTATE);     /* V.32bis has no cleardown in data mode */
                CHECK_EQ_I(v90m_retrain(cl.m), V90M_OK);            /* 7.1 */
                nc = na = 0;
            }
            if (k > k_rt && k_rt >= 0) {
                if (!sc.moving && sc.retraining) stopped = 1;
                if (stopped && sc.moving && !moving_again) {
                    /* (before it knew our AA for a retrain, 128 T of it,
                     * the answerer's receiver took it for data: 7.2 has
                     * nothing quicker; what it made of it is dropped) */
                    moving_again = 1; na = 0;
                    while (v90m_async_read(an.a, (uint8_t *)got_a, sizeof got_a) > 0) ;
                    v90m_async_write(cl.a, (const uint8_t *)"again", 5);
                }
            }
            nc += v90m_async_read(cl.a, (uint8_t *)got_c + nc, sizeof got_c - 1 - nc);
            na += v90m_async_read(an.a, (uint8_t *)got_a + na, sizeof got_a - 1 - na);
        }
        got_a[na] = 0;
        v90m_get_stats(cl.m, &st);
        v90m_get_state(cl.m, &sc);
        printf("  V.32bis retrain asked for by the caller: stopped %d, moving again %d, retrains %u; answerer got \"%s\"\n",
               stopped, moving_again, st.retrains, got_a);
        CHECK(stopped); CHECK(moving_again); CHECK_EQ_I(st.retrains, 1); CHECK_EQ_I(sc.connected, 1);
        CHECK(strcmp(got_a, "again") == 0);
    }
    v90m_destroy(cl.m); v90m_destroy(an.m); v90m_async_destroy(cl.a); v90m_async_destroy(an.a);

    /* V.34: an API caller offering V.34, V.32bis and V.22 to an API answerer
     * (its default modulations: V.90 too, which a caller without PCM does
     * not take) back to back; a retrain and then a cleardown from the caller */
    end_init(&cl, V90M_ROLE_ORIGINATE, V90M_MOD_V34 | V90M_MOD_V32BIS | V90M_MOD_V22);
    end_init(&an, V90M_ROLE_ANSWER, V90M_MOD_ALL_DEFAULT);
    nc = na = 0; c_rx = a_rx = 0;
    if (cl.m && an.m) {
        int stopped = 0, moving_again = 0, k_rt = -1, k_cd = -1, k_wr = -1, early = -9;
        v90m_stats st;
        for (k = 0; k < 8000 * 40; k++) {
            int16_t c_tx, a_tx;
            v90m_process_linear(cl.m, &c_rx, &c_tx, 1);
            v90m_process_linear(an.m, &a_rx, &a_tx, 1);
            a_rx = c_tx; c_rx = a_tx;
            v90m_get_state(cl.m, &sc);
            if (k == 8000) early = v90m_cleardown(cl.m);          /* still in V.8 */
            if (k_rt < 0 && sc.connected && sc.moving && k % 8000 == 0) {
                v90m_async_write(cl.a, (const uint8_t *)"from the caller", 15);
                v90m_async_write(an.a, (const uint8_t *)"from the answerer", 17);
                k_rt = k + 8000 * 2;
            }
            if (k == k_rt) {
                got_c[nc] = 0; got_a[na] = 0;
                v90m_get_state(an.m, &sa);
                v90m_get_stats(cl.m, &st); g1 = st; v90m_get_stats(an.m, &g2);
                printf("  V.34: caller %d %s %d/%d bit/s (V.8 %d), answerer %d %s %d/%d; SNR %.1f dB, round trip %d samples; caller got \"%s\", answerer got \"%s\"\n",
                       sc.connected, sc.modulation == V90M_CONN_V34 ? "V.34" : "?", sc.tx_bps, sc.rx_bps, sc.used_v8,
                       sa.connected, sa.modulation == V90M_CONN_V34 ? "V.34" : "?", sa.tx_bps, sa.rx_bps,
                       st.snr_db10 / 10.0, st.rtd, got_c, got_a);
                CHECK_EQ_I(early, V90M_ESTATE);
                CHECK_EQ_I(sc.modulation, V90M_CONN_V34); CHECK_EQ_I(sc.used_v8, 1); CHECK_EQ_I(sc.moving, 1);
                CHECK(sc.tx_bps >= 28800); CHECK(sc.rx_bps >= 28800);
                CHECK_EQ_I(sa.connected, 1); CHECK_EQ_I(sa.modulation, V90M_CONN_V34);
                CHECK_EQ_I(sa.tx_bps, sc.rx_bps); CHECK_EQ_I(sa.rx_bps, sc.tx_bps);
                CHECK_EQ_I(st.modulation, V90M_CONN_V34); CHECK_EQ_I(st.tx_bps, sc.tx_bps); CHECK_EQ_I(st.rx_bps, sc.rx_bps);
                CHECK(strcmp(got_c, "from the answerer") == 0);
                CHECK(strcmp(got_a, "from the caller") == 0);
                CHECK(st.snr_db10 > 300); CHECK(st.rtd >= 0 && st.rtd < 40); CHECK_EQ_I(st.retrains, 0);
                /* our V.34 transmit direction: the caller's projection and its
                 * MP's ask, answering only; the cap is off by default */
                { v90m_v34_cap v1, v2; v90m_get_v34_cap(cl.m, &v1); v90m_get_v34_cap(an.m, &v2);
                  CHECK_EQ_I(v1.proj_bps, 0); CHECK_EQ_I(v1.ask_bps, 0); CHECK_EQ_I(v1.capped, 0);
                  CHECK(v2.proj_bps >= 24000 && v2.proj_bps <= 33600 && v2.proj_bps % 2400 == 0);
                  CHECK(v2.ask_bps >= sa.tx_bps); CHECK_EQ_I(v2.capped, 0); }
                CHECK_EQ_I(cl.ev[0], V90M_EV_CONNECTED);
                CHECK_EQ_I(v90m_retrain(cl.m), V90M_OK);            /* 11.5.1.1 */
                nc = na = 0;
            }
            if (k > k_rt && k_rt >= 0 && k_cd < 0) {
                if (!sc.moving && sc.retraining) stopped = 1;
                if (stopped && sc.moving && !moving_again) { moving_again = 1; k_wr = k + 800; }
                if (k == k_wr) {
                    /* (until it knew our silence and Tone B for a retrain,
                     * about 130 ms, the answerer's receiver took them for
                     * data, and the start-stop framer may have a character
                     * begun in it that the first data completes: what it
                     * made of them is dropped) */
                    na = 0;
                    while (v90m_async_read(an.a, (uint8_t *)got_a, sizeof got_a) > 0) ;
                    v90m_async_write(cl.a, (const uint8_t *)"again", 5);
                    k_cd = k + 8000 * 2;
                }
            }
            if (k == k_cd) {
                got_a[na] = 0;
                v90m_get_stats(cl.m, &st);
                printf("  V.34 retrain asked for by the caller: stopped %d, moving again %d, retrains %u; answerer got \"%s\"\n",
                       stopped, moving_again, st.retrains, got_a);
                CHECK(strcmp(got_a, "again") == 0); CHECK_EQ_I(st.retrains, 1);
                CHECK_EQ_I(sc.connected, 1); CHECK_EQ_I(sc.moving, 1);
                CHECK_EQ_I(v90m_cleardown(cl.m), V90M_OK);          /* 11.7 */
            }
            if (k_cd >= 0 && k > k_cd + 8000) break;
            nc += v90m_async_read(cl.a, (uint8_t *)got_c + nc, sizeof got_c - 1 - nc);
            na += v90m_async_read(an.a, (uint8_t *)got_a + na, sizeof got_a - 1 - na);
        }
        CHECK(stopped); CHECK(moving_again); CHECK(k_cd >= 0);
        v90m_get_state(cl.m, &sc); v90m_get_state(an.m, &sa);
        printf("  V.34 cleardown by the caller: caller end %d, answerer end %d; caller events %d (last %d)\n",
               sc.end, sa.end, cl.n_ev, cl.n_ev > 0 && cl.n_ev <= 8 ? cl.ev[cl.n_ev - 1] : -1);
        CHECK_EQ_I(sc.end, V90M_END_CLEARDOWN_OURS); CHECK_EQ_I(sc.connected, 0);
        CHECK_EQ_I(sa.end, V90M_END_CLEARDOWN_FAR);
        CHECK(cl.n_ev <= 8 && cl.ev[cl.n_ev - 1] == V90M_EV_ENDED);
        CHECK(an.n_ev <= 8 && an.ev[an.n_ev - 1] == V90M_EV_ENDED);
        CHECK_EQ_I(v90m_cleardown(cl.m), V90M_ESTATE);
        /* ISP-3: the cleardown is no renegotiation; SNR and round trip outlive the call
         * as they were in data mode (a retrain's transients are not kept) */
        { v90m_stats e1, e2; v90m_get_stats(cl.m, &e1); v90m_get_stats(an.m, &e2);
          CHECK_EQ_I(e1.renegotiations, 0); CHECK_EQ_I(e2.renegotiations, 0);
          CHECK(abs(e1.snr_db10 - g1.snr_db10) <= 60); CHECK(abs(e2.snr_db10 - g2.snr_db10) <= 60);
          CHECK(abs(e1.rtd - g1.rtd) <= 2); CHECK(abs(e2.rtd - g2.rtd) <= 2);
          printf("  kept after the end: caller SNR %d rtd %d (in data %d, %d); answerer SNR %d rtd %d (%d, %d)\n",
                 e1.snr_db10, e1.rtd, g1.snr_db10, g1.rtd, e2.snr_db10, e2.rtd, g2.snr_db10, g2.rtd); }
    }
    v90m_destroy(cl.m); v90m_destroy(an.m); v90m_async_destroy(cl.a); v90m_async_destroy(an.a);

    /* V.90: an API caller offering V.90, V.34 and V.22 to an API answerer
     * (its default modulations) back to back. The 4-wire line passes the
     * answerer's codewords' levels to the caller as they are (a channel of
     * one tap), linear both ways; data both ways, a retrain asked for by the
     * caller (9.5.2.1), data again, a cleardown from the caller */
    end_init(&cl, V90M_ROLE_ORIGINATE, V90M_MOD_V90 | V90M_MOD_V34 | V90M_MOD_V22);
    end_init(&an, V90M_ROLE_ANSWER, V90M_MOD_ALL_DEFAULT);
    nc = na = 0; c_rx = a_rx = 0;
    if (cl.m && an.m) {
        int k_wr = -1, k_rt = -1, k_cd = -1, stopped = 0, n_ev0 = 0;
        v90m_stats st;
        for (k = 0; k < 8000 * 60; k++) {
            int16_t c_tx, a_tx;
            v90m_process_linear(cl.m, &c_rx, &c_tx, 1);
            v90m_process_linear(an.m, &a_rx, &a_tx, 1);
            a_rx = c_tx; c_rx = a_tx;
            v90m_get_state(cl.m, &sc); v90m_get_state(an.m, &sa);
            if (k_wr < 0 && sc.moving && sa.moving) {
                v90m_async_write(cl.a, (const uint8_t *)"from the caller", 15);
                v90m_async_write(an.a, (const uint8_t *)"from the answerer", 17);
                k_wr = k; k_rt = k + 8000 * 2;
            }
            if (k > k_rt && k_rt >= 0 && k_cd < 0) {
                /* the retrain: data stops, the rates stay, data moves again */
                if (!sc.moving && sc.retraining && sc.connected) stopped = 1;
                if (stopped && sc.moving && sa.moving) {
                    v90m_get_stats(cl.m, &st);
                    printf("  V.90 retrain asked for by the caller: moving again after %d ms, retrains %u (answerer: %d), %d/%d bit/s\n",
                           (k - k_rt) / 8, st.retrains, sa.retraining, sc.tx_bps, sc.rx_bps);
                    CHECK_EQ_I(st.retrains, 1); CHECK_EQ_I(sc.modulation, V90M_CONN_V90);
                    CHECK(sc.rx_bps >= 40000); CHECK_EQ_I(sa.tx_bps, sc.rx_bps); CHECK_EQ_I(sa.rx_bps, sc.tx_bps);
                    CHECK(cl.n_ev >= n_ev0 + 2 && cl.ev[n_ev0] == V90M_EV_DATA_STOPPED);
                    CHECK_EQ_I(st.renegotiations, 0);
                    k_cd = k + 8000;
                }
            }
            if (k == k_cd) CHECK_EQ_I(v90m_cleardown(cl.m), V90M_OK);          /* 9.7 */
            if (k == k_rt) {
                got_c[nc] = 0; got_a[na] = 0;
                v90m_get_stats(cl.m, &st); g1 = st; v90m_get_stats(an.m, &g2);
                printf("  V.90: caller %d %s %d/%d bit/s (V.8 %d), answerer %d %s %d/%d; SNR %.1f dB, round trip %d samples; caller got \"%s\", answerer got \"%s\"\n",
                       sc.connected, sc.modulation == V90M_CONN_V90 ? "V.90" : "?", sc.tx_bps, sc.rx_bps, sc.used_v8,
                       sa.connected, sa.modulation == V90M_CONN_V90 ? "V.90" : "?", sa.tx_bps, sa.rx_bps,
                       st.snr_db10 / 10.0, st.rtd, got_c, got_a);
                CHECK_EQ_I(sc.modulation, V90M_CONN_V90); CHECK_EQ_I(sc.used_v8, 1); CHECK_EQ_I(sc.moving, 1);
                CHECK(sc.rx_bps >= 40000); CHECK(sc.tx_bps >= 24000);
                CHECK_EQ_I(sa.modulation, V90M_CONN_V90);
                CHECK_EQ_I(sa.tx_bps, sc.rx_bps); CHECK_EQ_I(sa.rx_bps, sc.tx_bps);
                CHECK_EQ_I(st.tx_bps, sc.tx_bps); CHECK_EQ_I(st.rx_bps, sc.rx_bps);
                CHECK(strcmp(got_c, "from the answerer") == 0);
                CHECK(strcmp(got_a, "from the caller") == 0);
                CHECK(st.snr_db10 > 300); CHECK(st.rtd >= 0 && st.rtd < 80);
                n_ev0 = cl.n_ev;
                CHECK_EQ_I(v90m_retrain(cl.m), V90M_OK);            /* 9.5.2.1 */
                CHECK_EQ_I(v90m_retrain(cl.m), V90M_ESTATE);        /* one at a time */
            }
            if (k_cd >= 0 && k > k_cd + 8000 * 2) break;
            nc += v90m_async_read(cl.a, (uint8_t *)got_c + nc, sizeof got_c - 1 - nc);
            na += v90m_async_read(an.a, (uint8_t *)got_a + na, sizeof got_a - 1 - na);
        }
        CHECK(k_cd >= 0);
        v90m_get_state(cl.m, &sc); v90m_get_state(an.m, &sa);
        printf("  V.90 cleardown by the caller: caller end %d, answerer end %d\n", sc.end, sa.end);
        CHECK_EQ_I(sc.end, V90M_END_CLEARDOWN_OURS); CHECK_EQ_I(sc.connected, 0);
        CHECK_EQ_I(sa.end, V90M_END_CLEARDOWN_FAR);
        /* ISP-3: the cleardown is no renegotiation; SNR and round trip outlive the call
         * as they were in data mode (a retrain's transients are not kept) */
        { v90m_stats e1, e2; v90m_get_stats(cl.m, &e1); v90m_get_stats(an.m, &e2);
          CHECK_EQ_I(e1.renegotiations, 0); CHECK_EQ_I(e2.renegotiations, 0);
          CHECK(abs(e1.snr_db10 - g1.snr_db10) <= 60); CHECK(abs(e2.snr_db10 - g2.snr_db10) <= 60);
          CHECK(abs(e1.rtd - g1.rtd) <= 2); CHECK(abs(e2.rtd - g2.rtd) <= 2);
          printf("  kept after the end: caller SNR %d rtd %d (in data %d, %d); answerer SNR %d rtd %d (%d, %d)\n",
                 e1.snr_db10, e1.rtd, g1.snr_db10, g1.rtd, e2.snr_db10, e2.rtd, g2.snr_db10, g2.rtd); }
    }
    v90m_destroy(cl.m); v90m_destroy(an.m); v90m_async_destroy(cl.a); v90m_async_destroy(an.a);

    /* V.90: a retrain the answerer never answers (it is gone): the call ends
     * with V90M_END_RETRAIN_FAILED, reported as V90M_EV_ENDED */
    end_init(&cl, V90M_ROLE_ORIGINATE, V90M_MOD_V90 | V90M_MOD_V34 | V90M_MOD_V22);
    end_init(&an, V90M_ROLE_ANSWER, V90M_MOD_ALL_DEFAULT);
    c_rx = a_rx = 0;
    if (cl.m && an.m) {
        int k_rt = -1, gone = 0;
        for (k = 0; k < 8000 * 50; k++) {
            int16_t c_tx, a_tx;
            v90m_process_linear(cl.m, &c_rx, &c_tx, 1);
            v90m_process_linear(an.m, &a_rx, &a_tx, 1);
            a_rx = c_tx; c_rx = gone ? 0 : a_tx;
            v90m_get_state(cl.m, &sc); v90m_get_state(an.m, &sa);
            if (k_rt < 0 && sc.moving && sa.moving) k_rt = k + 8000;
            if (k == k_rt) { v90m_get_stats(cl.m, &g1); CHECK_EQ_I(v90m_retrain(cl.m), V90M_OK); gone = 1; }
            if (k_rt >= 0 && sc.end != V90M_END_NONE) break;
        }
        printf("  V.90 retrain never answered: caller end %d after %d ms, last event %d\n", sc.end, (k - k_rt) / 8,
               cl.n_ev > 0 && cl.n_ev <= 8 ? cl.ev[cl.n_ev - 1] : -1);
        CHECK_EQ_I(sc.end, V90M_END_RETRAIN_FAILED); CHECK_EQ_I(sc.connected, 0);
        { v90m_stats e; v90m_get_stats(cl.m, &e);       /* the call ended in a retrain: the figures are those of data mode */
          CHECK(g1.rtd >= 0); CHECK(abs(e.rtd - g1.rtd) <= 2); CHECK(abs(e.snr_db10 - g1.snr_db10) <= 60);
          CHECK_EQ_I(e.renegotiations, 0); }
        CHECK(cl.n_ev <= 8 && cl.ev[cl.n_ev - 1] == V90M_EV_ENDED);
        CHECK_EQ_I(v90m_retrain(cl.m), V90M_ESTATE);
    }
    v90m_destroy(cl.m); v90m_destroy(an.m); v90m_async_destroy(cl.a); v90m_async_destroy(an.a);

    /* V.92: an API caller offering V.92, V.90, V.34 and V.22 to an API
     * answerer with V.92 on, back to back as above; data both ways, PCM
     * upstream, a retrain asked for by the caller (9.7.2.1), data again, a
     * cleardown from the caller */
    end_init(&cl, V90M_ROLE_ORIGINATE, V90M_MOD_V92 | V90M_MOD_V90 | V90M_MOD_V34 | V90M_MOD_V22);
    end_init(&an, V90M_ROLE_ANSWER, V90M_MOD_ALL_DEFAULT | V90M_MOD_V92);
    nc = na = 0; c_rx = a_rx = 0;
    if (cl.m && an.m) {
        int k_wr = -1, k_rt = -1, k_cd = -1, stopped = 0, n_ev0 = 0;
        v90m_stats st;
        for (k = 0; k < 8000 * 70; k++) {
            int16_t c_tx, a_tx;
            v90m_process_linear(cl.m, &c_rx, &c_tx, 1);
            v90m_process_linear(an.m, &a_rx, &a_tx, 1);
            a_rx = c_tx; c_rx = a_tx;
            v90m_get_state(cl.m, &sc); v90m_get_state(an.m, &sa);
            if (k_wr < 0 && sc.moving && sa.moving) {
                v90m_async_write(cl.a, (const uint8_t *)"from the caller", 15);
                v90m_async_write(an.a, (const uint8_t *)"from the answerer", 17);
                k_wr = k; k_rt = k + 8000 * 2;
            }
            if (k > k_rt && k_rt >= 0 && k_cd < 0) {
                if (!sc.moving && sc.retraining && sc.connected) stopped = 1;
                if (stopped && sc.moving && sa.moving) {
                    v90m_get_stats(cl.m, &st);
                    printf("  V.92 retrain asked for by the caller: moving again after %d ms, retrains %u (answerer: %d), %d/%d bit/s\n",
                           (k - k_rt) / 8, st.retrains, sa.retraining, sc.tx_bps, sc.rx_bps);
                    CHECK_EQ_I(st.retrains, 1); CHECK_EQ_I(sc.modulation, V90M_CONN_V92);
                    CHECK(sc.rx_bps >= 40000); CHECK(sc.tx_bps >= 24000);
                    CHECK_EQ_I(sa.tx_bps, sc.rx_bps); CHECK_EQ_I(sa.rx_bps, sc.tx_bps);
                    CHECK(cl.n_ev >= n_ev0 + 2 && cl.ev[n_ev0] == V90M_EV_DATA_STOPPED);
                    CHECK_EQ_I(st.renegotiations, 0);
                    k_cd = k + 8000;
                }
            }
            if (k == k_cd) CHECK_EQ_I(v90m_cleardown(cl.m), V90M_OK);          /* 9.11/V.92 */
            if (k == k_rt) {
                got_c[nc] = 0; got_a[na] = 0;
                v90m_get_stats(cl.m, &st); g1 = st; v90m_get_stats(an.m, &g2);
                printf("  V.92: caller %d %s %d/%d bit/s (V.8 %d), answerer %d %s %d/%d; SNR %.1f dB, round trip %d samples; caller got \"%s\", answerer got \"%s\"\n",
                       sc.connected, sc.modulation == V90M_CONN_V92 ? "V.92" : "?", sc.tx_bps, sc.rx_bps, sc.used_v8,
                       sa.connected, sa.modulation == V90M_CONN_V92 ? "V.92" : "?", sa.tx_bps, sa.rx_bps,
                       st.snr_db10 / 10.0, st.rtd, got_c, got_a);
                CHECK_EQ_I(sc.modulation, V90M_CONN_V92); CHECK_EQ_I(sc.used_v8, 1); CHECK_EQ_I(sc.moving, 1);
                CHECK(sc.rx_bps >= 40000); CHECK(sc.tx_bps >= 24000);
                CHECK_EQ_I(sa.modulation, V90M_CONN_V92);
                CHECK_EQ_I(sa.tx_bps, sc.rx_bps); CHECK_EQ_I(sa.rx_bps, sc.tx_bps);
                CHECK_EQ_I(st.tx_bps, sc.tx_bps); CHECK_EQ_I(st.rx_bps, sc.rx_bps);
                CHECK(strcmp(got_c, "from the answerer") == 0);
                CHECK(strcmp(got_a, "from the caller") == 0);
                CHECK(st.snr_db10 > 300); CHECK(st.rtd >= 0 && st.rtd < 80);
                n_ev0 = cl.n_ev;
                CHECK_EQ_I(v90m_retrain(cl.m), V90M_OK);            /* 9.7.2.1 */
            }
            if (k_cd >= 0 && k > k_cd + 8000 * 3) break;
            nc += v90m_async_read(cl.a, (uint8_t *)got_c + nc, sizeof got_c - 1 - nc);
            na += v90m_async_read(an.a, (uint8_t *)got_a + na, sizeof got_a - 1 - na);
        }
        CHECK(k_cd >= 0);
        v90m_get_state(cl.m, &sc); v90m_get_state(an.m, &sa);
        printf("  V.92 cleardown by the caller: caller end %d, answerer end %d\n", sc.end, sa.end);
        CHECK_EQ_I(sc.end, V90M_END_CLEARDOWN_OURS); CHECK_EQ_I(sc.connected, 0);
        CHECK_EQ_I(sa.end, V90M_END_CLEARDOWN_FAR);
        /* ISP-3: the cleardown is no renegotiation; SNR and round trip outlive the call
         * as they were in data mode (a retrain's transients are not kept) */
        { v90m_stats e1, e2; v90m_get_stats(cl.m, &e1); v90m_get_stats(an.m, &e2);
          CHECK_EQ_I(e1.renegotiations, 0); CHECK_EQ_I(e2.renegotiations, 0);
          CHECK(abs(e1.snr_db10 - g1.snr_db10) <= 60); CHECK(abs(e2.snr_db10 - g2.snr_db10) <= 60);
          CHECK(abs(e1.rtd - g1.rtd) <= 2); CHECK(abs(e2.rtd - g2.rtd) <= 2);
          printf("  kept after the end: caller SNR %d rtd %d (in data %d, %d); answerer SNR %d rtd %d (%d, %d)\n",
                 e1.snr_db10, e1.rtd, g1.snr_db10, g1.rtd, e2.snr_db10, e2.rtd, g2.snr_db10, g2.rtd); }
    }
    v90m_destroy(cl.m); v90m_destroy(an.m); v90m_async_destroy(cl.a); v90m_async_destroy(an.a);

    /* nobody answers with a tone */
    end_init(&cl, V90M_ROLE_ORIGINATE, V90M_MOD_V22 | V90M_MOD_V21);
    for (k = 0, c_rx = 0; k < 8000 * 11; k++) { int16_t t; v90m_process_linear(cl.m, &c_rx, &t, 1); }
    v90m_get_state(cl.m, &sc);
    CHECK_EQ_I(sc.end, V90M_END_NO_ANSWER_TONE);
    CHECK_EQ_I(cl.n_ev, 1); CHECK_EQ_I(cl.ev[0], V90M_EV_ENDED);
    v90m_destroy(cl.m); v90m_async_destroy(cl.a);
}

/* ---- Bell 103 and Bell 212A callers: the library answers ----
 * The callers are as plain as the real ones (the same as in test_answer),
 * made of the dev archive's V.21 and V.22 parts. Our echo comes back at a
 * fifth of what we send, 21 samples late. */
typedef struct { v21mod_t mod; v21demod_t dem; arx_t uart; v14_t dte; int fbit, cd, on; int64_t thr; } b103_t;

static void b103_init(b103_t *b)
{
    memset(b, 0, sizeof *b);
    v21mod_init(&b->mod, BELL103_O_MARK, BELL103_O_SPACE, 8000, 300, 4243);
    v21demod_init(&b->dem, BELL103_A_MARK, BELL103_A_SPACE, 8000, 300);
    arx_init(&b->uart, 8000, 300);
    v14_init(&b->dte);
    b->thr = v21demod_energy_of(&b->dem, 1200); b->fbit = 1;
}

/* once it has heard 150 ms in its band (2025 / 2225 Hz), its mark and then
 * start-stop characters */
static int16_t b103_tick(b103_t *b, int16_t rx)
{
    int level = v21demod_tick(&b->dem, rx), heard = b->dem.energy >= b->thr, c, i, done;
    int16_t out;
    b->cd = heard ? b->cd + 1 : 0;
    if (b->cd > 150 * 8) b->on = 1;
    if (!b->on) return 0;
    c = arx_tick(&b->uart, heard ? level : 1);
    if (c >= 0) {
        v14_putbit(&b->dte, 0);
        for (i = 0; i < 8; i++) v14_putbit(&b->dte, (c >> i) & 1);
        v14_putbit(&b->dte, 1);
    }
    out = v21mod_tick(&b->mod, b->fbit, &done);
    if (done) b->fbit = v14_getbit(&b->dte) & 1;
    return out;
}

/* nothing but 2225 Hz (three 100 ms blocks in a row) is an answering modem
 * to it; then V.22 at 1200 bit/s as a caller */
typedef struct { v22bis_t m; v14_t dte; int on, run, n; double re, im, pw; } b212_t;

static int16_t b212_tick(b212_t *b, int16_t rx)
{
    if (!b->on) {
        double w = 2.0 * 3.14159265358979323846 * 2225.0 * b->n / 8000.0;
        b->re += rx * cos(w); b->im += rx * sin(w); b->pw += (double)rx * rx;
        if (++b->n < 800) return 0;
        b->run = (b->pw > 800.0 * 400 * 400 && (b->re * b->re + b->im * b->im) * 4 > b->pw * 800) ? b->run + 1 : 0;
        b->n = 0; b->re = b->im = b->pw = 0;
        if (b->run < 3) return 0;
        v22m_init(&b->m, V22_CALLER, 0, 3000, v14_getbit, v14_putbit, &b->dte);
        v22tx_set_mode(&b->m.tx, V22_TX_SB1_1200);
        b->m.state = V22S_TRAIN;
        b->on = 1;
    }
    return v22m_tick(&b->m, rx);
}

typedef struct {
    v90m_t *m; v90m_async_t *a;
    int bell212;                    /* which caller */
    b103_t c103; b212_t c212;
    int ev[8]; int n_ev;
    int16_t echo[32]; int epos;
    char got_a[64], got_c[64]; size_t na, nc;
    double connected_s;
} bell_t;

static void bell_event(void *u, v90m_event ev) { bell_t *b = u; if (b->n_ev < 8) b->ev[b->n_ev] = (int)ev; b->n_ev++; }
static int bell_get(void *u) { return v90m_async_getbit(((bell_t *)u)->a); }
static void bell_put(void *u, int bit) { v90m_async_putbit(((bell_t *)u)->a, bit); }

/* a call of `seconds` against the Bell 103 (bell212 = 0) or 212A caller;
 * once connected each side sends a line */
static int bell_call(bell_t *b, int bell212, unsigned mods, int seconds)
{
    static const char *msg_c = "caller says hello, 0123456789", *msg_a = "answerer replies: ~{}[] OK";
    v90m_cfg c; int err, n, sent = 0, at = -1;
    int16_t atx = 0, ctx = 0;
    memset(b, 0, sizeof *b);
    b->bell212 = bell212;
    b->a = v90m_async_create(&err);
    v90m_cfg_default(&c);
    c.modulations = mods;
    c.getbit = bell_get; c.putbit = bell_put; c.on_event = bell_event; c.user = b;
    b->m = v90m_create(&c, &err);
    CHECK(b->m != NULL);
    if (!b->m) { v90m_async_destroy(b->a); return 0; }
    b103_init(&b->c103); v14_init(&b->c212.dte);
    for (n = 0; n < seconds * 8000; n++) {
        v90m_state st;
        int16_t rx = (int16_t)(ctx + b->echo[(b->epos + 32 - 21) & 31] / 5), heard = atx;
        v90m_process_linear(b->m, &rx, &atx, 1);
        b->echo[b->epos] = atx; b->epos = (b->epos + 1) & 31;
        ctx = bell212 ? b212_tick(&b->c212, heard) : b103_tick(&b->c103, heard);
        v90m_get_state(b->m, &st);
        if (at < 0 && st.connected) { at = n; b->connected_s = n / 8000.0; }
        if (at >= 0 && !sent && n > at + 4000) {
            v14_write(bell212 ? &b->c212.dte : &b->c103.dte, (const uint8_t *)msg_c, (int)strlen(msg_c));
            v90m_async_write(b->a, (const uint8_t *)msg_a, strlen(msg_a));
            sent = 1;
        }
        if (sent) {
            b->na += v90m_async_read(b->a, (uint8_t *)b->got_a + b->na, 63 - b->na);
            b->nc += (size_t)v14_read(bell212 ? &b->c212.dte : &b->c103.dte, (uint8_t *)b->got_c + b->nc, (int)(63 - b->nc));
        }
    }    return 1;
}

static void bell_done(bell_t *b) { v90m_destroy(b->m); v90m_async_destroy(b->a); }

static void test_bell(void)
{
    static bell_t b;
    static const char *msg_c = "caller says hello, 0123456789", *msg_a = "answerer replies: ~{}[] OK";
    const unsigned ours = V90M_MOD_V22 | V90M_MOD_V21 | V90M_MOD_BELL103 | V90M_MOD_BELL212A;
    v90m_state st; v90m_stats sx;

    /* Bell 103: we answer on 2225 / 2025 Hz, 300 bit/s, start-stop */
    if (bell_call(&b, 0, ours, 12)) {
        v90m_get_state(b.m, &st); v90m_get_stats(b.m, &sx);
        printf("  Bell 103 through the API: connected at %.2f s, \"%s\" / \"%s\"\n", b.connected_s, b.got_a, b.got_c);
        CHECK_EQ_I(st.connected, 1); CHECK_EQ_I(st.modulation, V90M_CONN_BELL103);
        CHECK_EQ_I(st.tx_bps, 300); CHECK_EQ_I(st.rx_bps, 300);
        CHECK_EQ_I(st.used_v8, 0); CHECK_EQ_I(st.moving, 1); CHECK_EQ_I(st.end, V90M_END_NONE);
        CHECK_EQ_I(sx.modulation, V90M_CONN_BELL103); CHECK_EQ_I(sx.snr_db10, -1);
        CHECK(b.n_ev >= 2); CHECK_EQ_I(b.ev[0], V90M_EV_CONNECTED); CHECK_EQ_I(b.ev[1], V90M_EV_DATA_MOVING);
        CHECK(strcmp(b.got_a, msg_c) == 0); CHECK(strcmp(b.got_c, msg_a) == 0);
        bell_done(&b);
    }

    /* the same without V.22: the wait is V.21's */
    if (bell_call(&b, 0, V90M_MOD_V21 | V90M_MOD_BELL103, 12)) {
        v90m_get_state(b.m, &st);
        printf("  Bell 103 without V.22: connected at %.2f s\n", b.connected_s);
        CHECK_EQ_I(st.connected, 1); CHECK_EQ_I(st.modulation, V90M_CONN_BELL103); CHECK_EQ_I(st.tx_bps, 300);
        CHECK(strcmp(b.got_a, msg_c) == 0); CHECK(strcmp(b.got_c, msg_a) == 0);
        bell_done(&b);
    }

    /* not offered: never Bell 103, and nothing from that caller */
    if (bell_call(&b, 0, V90M_MOD_V22 | V90M_MOD_V21, 30)) {
        v90m_get_state(b.m, &st);
        CHECK(st.modulation != V90M_CONN_BELL103); CHECK_EQ_I((int)b.na, 0);
        bell_done(&b);
    }

    /* Bell 212A: 2225 Hz after the V.22bis answer sequence went unanswered,
     * then 1200 bit/s as V.22 */
    if (bell_call(&b, 1, ours, 16)) {
        v90m_get_state(b.m, &st); v90m_get_stats(b.m, &sx);
        printf("  Bell 212A through the API: connected at %.2f s, \"%s\" / \"%s\"\n", b.connected_s, b.got_a, b.got_c);
        CHECK_EQ_I(st.connected, 1); CHECK_EQ_I(st.modulation, V90M_CONN_BELL212A);
        CHECK_EQ_I(st.tx_bps, 1200); CHECK_EQ_I(st.rx_bps, 1200);
        CHECK_EQ_I(st.used_v8, 0); CHECK_EQ_I(st.moving, 1); CHECK_EQ_I(st.end, V90M_END_NONE);
        CHECK_EQ_I(sx.modulation, V90M_CONN_BELL212A);
        CHECK(b.n_ev >= 2); CHECK_EQ_I(b.ev[0], V90M_EV_CONNECTED); CHECK_EQ_I(b.ev[1], V90M_EV_DATA_MOVING);
        CHECK(strcmp(b.got_a, msg_c) == 0); CHECK(strcmp(b.got_c, msg_a) == 0);
        bell_done(&b);
    }

    /* not offered: that caller hears no 2225 Hz from us and stays silent */
    if (bell_call(&b, 1, V90M_MOD_V22 | V90M_MOD_V21 | V90M_MOD_BELL103, 30)) {
        v90m_get_state(b.m, &st);
        CHECK_EQ_I(st.connected, 0); CHECK_EQ_I(st.modulation, V90M_CONN_NONE);
        bell_done(&b);
    }
}

/* ---- Bell calls from the API: an API caller and an API answerer back to back ---- */
static int bell_orig(unsigned ours, unsigned theirs, int seconds, v90m_state *sc, v90m_state *sa, char *got_c, char *got_a)
{
    static end_t cl, an;
    int16_t c_rx = 0, a_rx = 0;
    size_t nc = 0, na = 0;
    int k, k_wr = -1;
    end_init(&cl, V90M_ROLE_ORIGINATE, ours);
    end_init(&an, V90M_ROLE_ANSWER, theirs);
    if (!cl.m || !an.m) return 0;
    for (k = 0; k < 8000 * seconds; k++) {
        int16_t c_tx, a_tx;
        v90m_process_linear(cl.m, &c_rx, &c_tx, 1);
        v90m_process_linear(an.m, &a_rx, &a_tx, 1);
        a_rx = (int16_t)(c_tx + a_tx / 5); c_rx = (int16_t)(a_tx + c_tx / 5);     /* and a fifth of each one's own signal */
        v90m_get_state(cl.m, sc); v90m_get_state(an.m, sa);
        if (k_wr < 0 && sc->moving && sa->moving) {
            k_wr = k + 4000;
        }
        if (k == k_wr) {
            v90m_async_write(cl.a, (const uint8_t *)"from the caller", 15);
            v90m_async_write(an.a, (const uint8_t *)"from the answerer", 17);
        }
        nc += v90m_async_read(cl.a, (uint8_t *)got_c + nc, 63 - nc);
        na += v90m_async_read(an.a, (uint8_t *)got_a + na, 63 - na);
    }
    got_c[nc] = 0; got_a[na] = 0;
    v90m_get_state(cl.m, sc); v90m_get_state(an.m, sa);
    {
        v90m_stats st;
        v90m_get_stats(cl.m, &st);
        if (sc->connected) {
            CHECK_EQ_I(st.modulation, sc->modulation);
            if (sc->modulation == V90M_CONN_BELL103) CHECK_EQ_I(st.snr_db10, -1);
            if (sc->modulation == V90M_CONN_BELL103 || sc->modulation == V90M_CONN_BELL212A) {
                CHECK_EQ_I(v90m_retrain(cl.m), V90M_ESTATE);      /* neither has a retrain */
                CHECK_EQ_I(v90m_cleardown(cl.m), V90M_ESTATE);
            }
        }
    }
    v90m_destroy(cl.m); v90m_destroy(an.m); v90m_async_destroy(cl.a); v90m_async_destroy(an.a);
    return 1;
}

static void test_bell_originate(void)
{
    const unsigned theirs = V90M_MOD_V22 | V90M_MOD_V21 | V90M_MOD_BELL103 | V90M_MOD_BELL212A;
    v90m_state sc, sa; char got_c[64], got_a[64];

    if (bell_orig(V90M_MOD_BELL103, theirs, 14, &sc, &sa, got_c, got_a)) {
        printf("  API Bell 103 caller: %d mod %d %d/%d bit/s (V.8 %d), answerer mod %d; caller got \"%s\", answerer got \"%s\"\n",
               sc.connected, sc.modulation, sc.tx_bps, sc.rx_bps, sc.used_v8, sa.modulation, got_c, got_a);
        CHECK_EQ_I(sc.connected, 1); CHECK_EQ_I(sc.modulation, V90M_CONN_BELL103);
        CHECK_EQ_I(sc.tx_bps, 300); CHECK_EQ_I(sc.rx_bps, 300); CHECK_EQ_I(sc.used_v8, 0); CHECK_EQ_I(sc.moving, 1);
        CHECK_EQ_I(sa.modulation, V90M_CONN_BELL103);
        CHECK(strcmp(got_c, "from the answerer") == 0); CHECK(strcmp(got_a, "from the caller") == 0);
    }
    if (bell_orig(V90M_MOD_BELL212A | V90M_MOD_BELL103, theirs, 18, &sc, &sa, got_c, got_a)) {
        printf("  API Bell 212A caller: %d mod %d %d/%d bit/s (V.8 %d), answerer mod %d; caller got \"%s\", answerer got \"%s\"\n",
               sc.connected, sc.modulation, sc.tx_bps, sc.rx_bps, sc.used_v8, sa.modulation, got_c, got_a);
        CHECK_EQ_I(sc.connected, 1); CHECK_EQ_I(sc.modulation, V90M_CONN_BELL212A);
        CHECK_EQ_I(sc.tx_bps, 1200); CHECK_EQ_I(sc.rx_bps, 1200); CHECK_EQ_I(sc.used_v8, 0); CHECK_EQ_I(sc.moving, 1);
        CHECK_EQ_I(sa.modulation, V90M_CONN_BELL212A);
        CHECK(strcmp(got_c, "from the answerer") == 0); CHECK(strcmp(got_a, "from the caller") == 0);
    }
    /* Bell and V.22 offered, the answerer speaks V.8: V.8 decides */
    if (bell_orig(V90M_MOD_V22 | V90M_MOD_V21 | V90M_MOD_BELL212A | V90M_MOD_BELL103, theirs, 10, &sc, &sa, got_c, got_a)) {
        printf("  API caller with V.22 and Bell: mod %d %d bit/s (V.8 %d)\n", sc.modulation, sc.tx_bps, sc.used_v8);
        CHECK_EQ_I(sc.modulation, V90M_CONN_V22BIS); CHECK_EQ_I(sc.used_v8, 1);
        CHECK(strcmp(got_c, "from the answerer") == 0); CHECK(strcmp(got_a, "from the caller") == 0);
    }
}

/* ---- x2: the simulated client (sim/x2call) calls the library ---- */
#define NEV 16
static int x2_ev[NEV], x2_nev;
static void x2_on_event(void *user, v90m_event ev) { (void)user; if (x2_nev < NEV) x2_ev[x2_nev] = (int)ev; x2_nev++; }
static int ones_get(void *u) { (void)u; return 1; }
static void bits_put(void *u, int b) { (void)u; (void)b; }

static void test_x2(void)
{
    static x2call_t x;
    static uint8_t down[64];
    x2call_cfg xc; v90m_cfg c; v90m_state st; v90m_stats sx;
    v90m_t *m; int err;
    long n, data_at = -1;
    uint8_t rx = 0xff, tx;

    v90m_cfg_default(&c);
    c.modulations |= V90M_MOD_X2;
    c.getbit = ones_get; c.putbit = bits_put; c.on_event = x2_on_event;
    m = v90m_create(&c, &err);
    CHECK(m != NULL);
    if (!m) return;
    memset(&xc, 0, sizeof xc);
    xc.level = 3000; xc.max_index = 1; xc.up_mask = 0x03FE;
    xc.getbit = ones_get; xc.putbit = bits_put;
    x2call_init(&x, &xc);
    memset(down, 0x7f, sizeof down);
    for (n = 0; n < 8000L * 20; n++) {
        int16_t s;
        v90m_process_g711(m, &rx, &tx, 1);
        down[n & 63] = tx;
        s = x2call_tick(&x, down[(n - 30) & 63]);
        rx = v90m_g711_encode(0, (int16_t)(s / 2));
        v90m_get_state(m, &st);
        if (st.connected && data_at < 0) data_at = n;
        if (data_at >= 0 && n == data_at + 8000) {
            /* x2 has no cleardown signal: we go silent, the call ends as ours */
            v90m_get_stats(m, &sx);
            printf("  API x2 call: mod %d, %d / %d bit/s, SNR %.1f dB, rtd %d, echo delay %d\n", st.modulation,
                   st.tx_bps, st.rx_bps, sx.snr_db10 / 10.0, sx.rtd, sx.echo_delay);
            CHECK_EQ_I(st.modulation, V90M_CONN_X2); CHECK_EQ_I(sx.modulation, V90M_CONN_X2);
            CHECK_EQ_I(st.tx_bps, 32000); CHECK_EQ_I(st.rx_bps, 24000);
            CHECK_EQ_I(st.moving, 1); CHECK_EQ_I(st.used_v8, 1); CHECK_EQ_I(st.end, V90M_END_NONE);
            CHECK(sx.snr_db10 > 200); CHECK(sx.rtd > 0); CHECK(sx.echo_delay >= 0);
            CHECK_EQ_I(v90m_cleardown(m), V90M_OK);
        }
        if (st.end != V90M_END_NONE) break;
    }
    v90m_get_state(m, &st);
    CHECK(data_at > 0);
    CHECK_EQ_I(st.end, V90M_END_CLEARDOWN_OURS);
    CHECK(x2_nev >= 3);
    { v90m_stats e; v90m_get_stats(m, &e);                /* ISP-3: kept after the end, as in data mode */
      CHECK_EQ_I(e.renegotiations, 0); CHECK(abs(e.snr_db10 - sx.snr_db10) <= 60); CHECK(abs(e.rtd - sx.rtd) <= 2); }
    CHECK_EQ_I(x2_ev[0], V90M_EV_CONNECTED); CHECK_EQ_I(x2_ev[1], V90M_EV_DATA_MOVING);
    CHECK_EQ_I(x2_ev[x2_nev - 1], V90M_EV_ENDED);
    CHECK_EQ_I(v90m_cleardown(m), V90M_ESTATE);           /* over: nothing to send */
    v90m_destroy(m);
}

/* ---- K56flex: the simulated client (sim/k56call) calls the library. Its
 * INFO1c takes K56flex up at 3200 baud: our INFO1a goes out flagged, and
 * K56flex's start-up to data mode, 32000 down (it asks r = 1). There we
 * never retrain (V90M_ESTATE); our cleardown ends the call as ours. With
 * the client silent in data mode, the call ends as the line's loss. ---- */
static void k56_call(int silent, long *data_at, v90m_state *st, v90m_stats *sx, int *rt)
{
    static k56call_t k;
    static uint8_t down[64];
    k56call_cfg kc; v90m_cfg c;
    v90m_t *m; int err;
    long n;
    uint8_t rx = 0xff, tx;

    v90m_cfg_default(&c);
    c.modulations |= V90M_MOD_K56 | V90M_OPT_K56_V2_ONLY;     /* 0.7.1's CL: the outputs as written (test_k56_versions: 0x43) */
    c.getbit = ones_get; c.putbit = bits_put; c.on_event = x2_on_event;
    x2_nev = 0; *data_at = -1; *rt = 0;
    memset(sx, 0, sizeof *sx);
    m = v90m_create(&c, &err);
    CHECK(m != NULL);
    if (!m) return;
    k56call_default(&kc, 3000);
    kc.rate = 1; kc.silent = silent;
    kc.getbit = ones_get; kc.putbit = bits_put;
    k56call_init(&k, &kc);
    memset(down, 0xff, sizeof down);
    for (n = 0; n < 8000L * 40; n++) {
        int16_t s;
        v90m_process_g711(m, &rx, &tx, 1);
        down[n & 63] = tx;
        s = k56call_tick(&k, down[(n - 30) & 63]);
        rx = v90m_g711_encode(0, (int16_t)(s / 2));
        v90m_get_state(m, st);
        if (st->connected && *data_at < 0) *data_at = n;
        if (!silent && *data_at >= 0 && n == *data_at + 8000) {
            v90m_get_stats(m, sx);
            *rt = v90m_retrain(m);
            CHECK_EQ_I(v90m_cleardown(m), V90M_OK);
            /* silence at once */
            v90m_process_g711(m, &rx, &tx, 1);
            CHECK_EQ_I(tx, 0xff);
        }
        if (st->end != V90M_END_NONE) break;
    }
    v90m_get_state(m, st);
    if (!silent) CHECK_EQ_I(v90m_cleardown(m), V90M_ESTATE);    /* over: nothing to send */
    if (!silent) { v90m_stats e; v90m_get_stats(m, &e); CHECK_EQ_I(e.renegotiations, 0);
                   CHECK(abs(e.snr_db10 - sx->snr_db10) <= 60); CHECK(abs(e.rtd - sx->rtd) <= 2); }
    v90m_destroy(m);
}

static void test_k56(void)
{
    v90m_state st; v90m_stats sx;
    long data_at;
    int rt;

    k56_call(K56C_SIL_NONE, &data_at, &st, &sx, &rt);
    printf("  API K56flex call: mod %d, %d / %d bit/s, SNR %.1f dB, rtd %d, echo delay %d; retrain %d; end %d\n",
           sx.modulation, sx.tx_bps, sx.rx_bps, sx.snr_db10 / 10.0, sx.rtd, sx.echo_delay, rt, (int)st.end);
    CHECK(data_at > 0);
    CHECK_EQ_I(sx.modulation, V90M_CONN_K56FLEX);
    CHECK_EQ_I(sx.tx_bps, 32000); CHECK(sx.rx_bps >= 24000 && sx.rx_bps <= 31200);   /* what the line gave (0.8.0) */
    CHECK(sx.snr_db10 > 200); CHECK(sx.rtd > 0); CHECK(sx.echo_delay >= 0);
    CHECK_EQ_I(rt, V90M_ESTATE);
    CHECK_EQ_I(st.end, V90M_END_CLEARDOWN_OURS); CHECK_EQ_I(st.used_v8, 1);
    CHECK(x2_nev >= 3 && x2_nev <= NEV);
    if (x2_nev >= 3 && x2_nev <= NEV) {
        CHECK_EQ_I(x2_ev[0], V90M_EV_CONNECTED); CHECK_EQ_I(x2_ev[1], V90M_EV_DATA_MOVING);
        CHECK_EQ_I(x2_ev[x2_nev - 1], V90M_EV_ENDED);
    }

    k56_call(K56C_SIL_DATA, &data_at, &st, &sx, &rt);
    printf("  API K56flex call, the client silent in data mode: end %d\n", (int)st.end);
    CHECK(data_at > 0);
    CHECK_EQ_I(st.end, V90M_END_LOST);
}

/* K56flex's versions (0.7.2, v90m_get_k56): the simulated client, SM56's
 * V.8bis (it echoes our version octet less 0x40) or a Rockwell controller's
 * of version mask vers, against our CL with the options given, until data
 * mode (K56flex or V.34) or 30 s; what v90m_get_k56 says, and the
 * modulation. ---- */
static void k56_ver_call(int vers, unsigned opts, v90m_k56 *k, v90m_conn *conn)
{
    v90m_state st0, *st = &st0;
    static k56call_t kc_;
    static uint8_t down[64];
    k56call_cfg kc; v90m_cfg c;
    v90m_t *m; int err;
    long n;
    uint8_t rx = 0xff, tx;

    memset(k, 0x55, sizeof *k);
    memset(st, 0, sizeof *st);
    *conn = V90M_CONN_NONE;
    v90m_cfg_default(&c);
    c.modulations |= V90M_MOD_K56 | opts;
    c.getbit = ones_get; c.putbit = bits_put;
    m = v90m_create(&c, &err);
    CHECK(m != NULL);
    if (!m) return;
    k56call_default(&kc, 3000);
    kc.rate = 1; kc.vers = vers;
    if (opts & V90M_OPT_K56_REAL) kc.prof = &k56tx_prof_real;
    if ((opts & V90M_OPT_K56_V1_NO_TRN1B) && vers == 1) kc.prof = &k56tx_prof_sm56_v1;
    kc.getbit = ones_get; kc.putbit = bits_put;
    k56call_init(&kc_, &kc);
    memset(down, 0xff, sizeof down);
    v90m_get_k56(m, k);                                 /* before V.8bis has ended: all 0 */
    CHECK(k->offered == 0 && k->exchanged == 0 && k->chosen == 0 && k->declined == 0 && k->agreed == 0);
    CHECK(k->profile == 0 && k->law == 0 && k->trn1b == 0 && k->js_words == 0);
    for (n = 0; n < 8000L * 30; n++) {
        int16_t s;
        v90m_process_g711(m, &rx, &tx, 1);
        down[n & 63] = tx;
        s = k56call_tick(&kc_, down[(n - 30) & 63]);
        rx = v90m_g711_encode(0, (int16_t)(s / 2));
        v90m_get_state(m, st);
        if (st->connected || st->end != V90M_END_NONE) break;
    }
    v90m_get_k56(m, k);
    if (st->connected) *conn = st->modulation;
    /* kept to the end, gone at v90m_reset */
    {
        v90m_k56 z;
        CHECK_EQ_I(v90m_cleardown(m), V90M_OK);
        for (n = 0; n < 8000L * 5 && st->end == V90M_END_NONE; n++) { v90m_process_g711(m, &rx, &tx, 1); v90m_get_state(m, st); }
        v90m_get_k56(m, &z);
        CHECK(memcmp(&z, k, sizeof z) == 0);
        CHECK_EQ_I(v90m_reset(m, &c), V90M_OK);
        v90m_get_k56(m, &z);
        CHECK(z.offered == 0 && z.exchanged == 0 && z.chosen == 0 && z.declined == 0 && z.agreed == 0);
        CHECK(z.profile == 0 && z.law == 0 && z.trn1b == 0 && z.js_words == 0);
    }
    v90m_destroy(m);
}

static void test_k56_versions(void)
{
    /* (0.8.0: profile and trn1b, and js_words: 4 for SM56's profile, more
     * for the real one; law 0 in each) */
    static const struct { int vers; unsigned opts; int offered, exchanged, chosen, declined, agreed; v90m_conn conn; const char *what;
                          int profile, trn1b, js_words; } t[] = {
        { 0, 0, 3, 1, 2, 0, 1, V90M_CONN_K56FLEX, "SM56, our CL 0x43", 0, 1, 4 },
        { 3, 0, 3, 1, 2, 0, 1, V90M_CONN_K56FLEX, "versions 1 and 2, our CL 0x43", 0, 1, 4 },
        { 1, 0, 3, 1, 1, 1, 0, V90M_CONN_V34, "version 1 alone, our CL 0x43", 0, 0, 0 },
        { 1, V90M_OPT_K56_V2_ONLY, 2, 0, 0, 0, 0, V90M_CONN_V34, "version 1 alone, our CL 0x42", 0, 0, 0 },
        { 0, V90M_OPT_K56_V2_ONLY, 2, 1, 2, 0, 1, V90M_CONN_K56FLEX, "SM56, our CL 0x42", 0, 1, 4 },
        { 1, V90M_OPT_K56_V1, 3, 1, 1, 0, 1, V90M_CONN_K56FLEX, "version 1 alone, V90M_OPT_K56_V1", 0, 1, 4 },
        { 1, V90M_OPT_K56_V1 | V90M_OPT_K56_V2_ONLY, 2, 0, 0, 0, 0, V90M_CONN_V34, "version 1 alone, both options", 0, 0, 0 },
        { 0, V90M_OPT_K56_REAL, 3, 1, 2, 0, 1, V90M_CONN_K56FLEX, "SM56, V90M_OPT_K56_REAL", 1, 1, -1 },
        { 1, V90M_OPT_K56_V1 | V90M_OPT_K56_V1_NO_TRN1B, 3, 1, 1, 0, 1, V90M_CONN_K56FLEX,
          "version 1 alone, V90M_OPT_K56_V1 and _V1_NO_TRN1B", 0, 0, 4 },
    };
    v90m_k56 k;
    unsigned j;
    for (j = 0; j < sizeof t / sizeof t[0]; j++) {
        v90m_conn mod;
        k56_ver_call(t[j].vers, t[j].opts, &k, &mod);
        printf("  API K56flex versions, %s: offered %d, exchanged %d, chosen %d, declined %d, agreed %d; %s;"
               " profile %d, law %d, trn1b %d, js_words %d\n",
               t[j].what, k.offered, k.exchanged, k.chosen, k.declined, k.agreed, v90m_conn_name(mod),
               k.profile, k.law, k.trn1b, k.js_words);
        CHECK_EQ_I(k.profile, t[j].profile); CHECK_EQ_I(k.trn1b, t[j].trn1b); CHECK_EQ_I(k.law, 0);
        if (t[j].js_words >= 0) CHECK_EQ_I(k.js_words, t[j].js_words); else CHECK(k.js_words > 4);
        CHECK_EQ_I(k.offered, t[j].offered); CHECK_EQ_I(k.exchanged, t[j].exchanged); CHECK_EQ_I(k.chosen, t[j].chosen);
        CHECK_EQ_I(k.declined, t[j].declined); CHECK_EQ_I(k.agreed, t[j].agreed);
        CHECK_EQ_I(mod, t[j].conn);
    }
    /* calling, NULL */
    {
        v90m_cfg c; v90m_t *m; int err;
        v90m_cfg_default(&c); c.role = V90M_ROLE_ORIGINATE;
        m = v90m_create(&c, &err);
        memset(&k, 0x55, sizeof k); v90m_get_k56(m, &k);
        CHECK(k.offered == 0 && k.exchanged == 0 && k.chosen == 0 && k.declined == 0 && k.agreed == 0);
        CHECK(k.profile == 0 && k.law == 0 && k.trn1b == 0 && k.js_words == 0);
        memset(&k, 0x55, sizeof k); v90m_get_k56(NULL, &k);           /* NULL: nothing */
        CHECK_EQ_I(k.offered, 0x55555555); v90m_get_k56(m, NULL);
        v90m_destroy(m);
    }
}

/* K56flex: the client's renegotiations (sim/k56call), 1 s into data mode
 * from r = 13 to 10, 1 s into that data to 12: each gives DATA_STOPPED,
 * RATES (tx_bps 50000, then 54000), DATA_MOVING; then our cleardown. Its
 * renegotiation MP with rate 0 ends the call as the far end's cleardown;
 * the client silent after its renegotiation's S, as K56flex's failure.
 * TEST_SHORT (32-bit ARM under qemu, test/test.h): the one to 10 only, and
 * not the silent client (test_answer_k56 has it). */
#ifdef TEST_SHORT
#define K56_RENEGS 1
#else
#define K56_RENEGS 2
#endif
static void k56_reneg_call(int mode, v90m_state *st, int *bps, int *nbps, unsigned *renegs)
{
    static k56call_t k;
    static uint8_t down[64];
    k56call_cfg kc; v90m_cfg c;
    v90m_t *m; int err, nmove = 0, last = 0;
    long n, cd_at = -1;
    uint8_t rx = 0xff, tx;

    v90m_cfg_default(&c);
    c.modulations |= V90M_MOD_K56 | V90M_OPT_K56_V2_ONLY;     /* 0.7.1's CL: the outputs as written (test_k56_versions: 0x43) */
    c.getbit = ones_get; c.putbit = bits_put; c.on_event = x2_on_event;
    x2_nev = 0; *nbps = 0;
    m = v90m_create(&c, &err);
    CHECK(m != NULL);
    if (!m) return;
    k56call_default(&kc, 3000);
    kc.rate = mode ? 1 : 13;
    kc.reneg_ms = 1000; kc.reneg_rate = mode ? 1 : 10;
    if (!mode && K56_RENEGS == 2) { kc.reneg_ms2 = 1000; kc.reneg_rate2 = 12; }
    kc.reneg_rate0 = mode == 1;
    if (mode == 2) kc.silent = K56C_SIL_RENEG;
    kc.getbit = ones_get; kc.putbit = bits_put;
    k56call_init(&k, &kc);
    memset(down, 0xff, sizeof down);
    for (n = 0; n < 8000L * 50; n++) {
        int16_t s;
        v90m_process_g711(m, &rx, &tx, 1);
        down[n & 63] = tx;
        s = k56call_tick(&k, down[(n - 30) & 63]);
        rx = v90m_g711_encode(0, (int16_t)(s / 2));
        v90m_get_state(m, st);
        for (; last < x2_nev && last < NEV; last++) {
            if (x2_ev[last] == V90M_EV_RATES && *nbps < 4) bps[(*nbps)++] = st->tx_bps;
            if (x2_ev[last] == V90M_EV_DATA_MOVING && ++nmove == K56_RENEGS + 1) cd_at = n + 8000;
        }
        if (n == cd_at) CHECK_EQ_I(v90m_cleardown(m), V90M_OK);
        if (st->end != V90M_END_NONE) break;
    }
    v90m_get_state(m, st);
    { v90m_stats sx; v90m_get_stats(m, &sx); *renegs = sx.renegotiations; }
    v90m_destroy(m);
}

static void test_k56_reneg(void)
{
    /* CONNECTED, DATA_MOVING; DATA_STOPPED, RATES, DATA_MOVING for each
     * renegotiation; DATA_STOPPED, ENDED at our cleardown */
    enum { NWANT = 2 + 3 * K56_RENEGS + 2 };
    static const int bps_want[2] = { 50000, 54000 };
    int want[NWANT], nw = 0;
    v90m_state st;
    int bps[4], nbps, k;
    unsigned renegs;

    want[nw++] = V90M_EV_CONNECTED; want[nw++] = V90M_EV_DATA_MOVING;
    for (k = 0; k < K56_RENEGS; k++) {
        want[nw++] = V90M_EV_DATA_STOPPED; want[nw++] = V90M_EV_RATES; want[nw++] = V90M_EV_DATA_MOVING;
    }
    want[nw++] = V90M_EV_DATA_STOPPED; want[nw++] = V90M_EV_ENDED;

    k56_reneg_call(0, &st, bps, &nbps, &renegs);
    printf("  API K56flex call, the client's renegotiations to %s: %d events (",
           K56_RENEGS == 2 ? "10 and 12" : "10", x2_nev);
    for (k = 0; k < x2_nev && k < NEV; k++) printf("%s%d", k ? " " : "", x2_ev[k]);
    printf("), tx_bps at RATES");
    for (k = 0; k < nbps; k++) printf("%s %d", k ? "," : "", bps[k]);
    printf("; end %d\n", (int)st.end);
    CHECK_EQ_I(x2_nev, NWANT);
    for (k = 0; k < NWANT && k < x2_nev; k++) CHECK_EQ_I(x2_ev[k], want[k]);
    CHECK_EQ_I(nbps, K56_RENEGS);
    CHECK_EQ_I(renegs, K56_RENEGS);             /* renegotiations, not retrains */
    for (k = 0; k < K56_RENEGS && k < nbps; k++) CHECK_EQ_I(bps[k], bps_want[k]);
    CHECK_EQ_I(st.end, V90M_END_CLEARDOWN_OURS);

    k56_reneg_call(1, &st, bps, &nbps, &renegs);
    printf("  API K56flex call, a renegotiation MP with rate 0: end %d\n", (int)st.end);
    CHECK_EQ_I(st.end, V90M_END_CLEARDOWN_FAR);
    CHECK(x2_nev >= 4 && x2_ev[2] == V90M_EV_DATA_STOPPED);

#ifndef TEST_SHORT
    k56_reneg_call(2, &st, bps, &nbps, &renegs);
    printf("  API K56flex call, the client silent after its renegotiation's S: end %d\n", (int)st.end);
    CHECK_EQ_I(st.end, V90M_END_K56_FAILED);
    CHECK(x2_nev >= 4 && x2_ev[2] == V90M_EV_DATA_STOPPED);
#endif
}

/* K56flex: the client's retrain (sim/k56call) 1 s into data mode: DATA_STOPPED
 * (retraining 1, not a renegotiation), DATA_MOVING again at the same rates,
 * retrains 1; v90m_retrain in it V90M_ESTATE (we never retrain); then our
 * cleardown. Three in a row, 300 ms into data mode each: the third ends the
 * call as K56flex's (not under TEST_SHORT: test_answer_k56 has it on the
 * host). */
static void k56_retrain_call(int three, v90m_state *st, v90m_stats *sx, int *rt_ret, int *rt_seen)
{
    static k56call_t k;
    static uint8_t down[64];
    k56call_cfg kc; v90m_cfg c;
    v90m_t *m; int err, nmove = 0, last = 0;
    long n, cd_at = -1;
    uint8_t rx = 0xff, tx;

    v90m_cfg_default(&c);
    c.modulations |= V90M_MOD_K56 | V90M_OPT_K56_V2_ONLY;     /* 0.7.1's CL: the outputs as written (test_k56_versions: 0x43) */
    c.getbit = ones_get; c.putbit = bits_put; c.on_event = x2_on_event;
    x2_nev = 0; *rt_ret = 1; *rt_seen = 0;
    m = v90m_create(&c, &err);
    CHECK(m != NULL);
    if (!m) return;
    k56call_default(&kc, 3000);
    kc.rate = 1;
    kc.retrain_ms = three ? 300 : 1000; kc.retrains = three ? 3 : 1;
    kc.getbit = ones_get; kc.putbit = bits_put;
    k56call_init(&k, &kc);
    memset(down, 0xff, sizeof down);
    for (n = 0; n < 8000L * 60; n++) {
        int16_t s;
        v90m_process_g711(m, &rx, &tx, 1);
        down[n & 63] = tx;
        s = k56call_tick(&k, down[(n - 30) & 63]);
        rx = v90m_g711_encode(0, (int16_t)(s / 2));
        v90m_get_state(m, st);
        if (st->retraining && !*rt_seen) { *rt_seen = 1; *rt_ret = v90m_retrain(m); }
        for (; last < x2_nev && last < NEV; last++)
            if (x2_ev[last] == V90M_EV_DATA_MOVING && ++nmove == 2 && !three) cd_at = n + 8000;
        if (n == cd_at) CHECK_EQ_I(v90m_cleardown(m), V90M_OK);
        if (st->end != V90M_END_NONE) break;
    }
    v90m_get_state(m, st);
    v90m_get_stats(m, sx);
    v90m_destroy(m);
}

static void test_k56_retrain(void)
{
    static const int want[6] = { V90M_EV_CONNECTED, V90M_EV_DATA_MOVING, V90M_EV_DATA_STOPPED,
                                 V90M_EV_DATA_MOVING, V90M_EV_DATA_STOPPED, V90M_EV_ENDED };
    v90m_state st; v90m_stats sx;
    int rt_ret, rt_seen, k;

    k56_retrain_call(0, &st, &sx, &rt_ret, &rt_seen);
    printf("  API K56flex call, the client's retrain: %d events (", x2_nev);
    for (k = 0; k < x2_nev && k < NEV; k++) printf("%s%d", k ? " " : "", x2_ev[k]);
    printf("), retrains %u, renegotiations %u, v90m_retrain in it %d; end %d\n", sx.retrains,
           sx.renegotiations, rt_ret, (int)st.end);
    CHECK_EQ_I(x2_nev, 6);
    for (k = 0; k < 6 && k < x2_nev; k++) CHECK_EQ_I(x2_ev[k], want[k]);
    CHECK_EQ_I(rt_seen, 1); CHECK_EQ_I(rt_ret, V90M_ESTATE);
    CHECK_EQ_I(sx.retrains, 1); CHECK_EQ_I(sx.renegotiations, 0);
    CHECK_EQ_I(st.end, V90M_END_CLEARDOWN_OURS);

#ifndef TEST_SHORT
    k56_retrain_call(1, &st, &sx, &rt_ret, &rt_seen);
    printf("  API K56flex call, three retrains in a row: retrains %u, end %d\n", sx.retrains, (int)st.end);
    CHECK_EQ_I(sx.retrains, 3);
    CHECK_EQ_I(st.end, V90M_END_K56_FAILED);
#endif
}

/* ---- how an answered call ends (docs/answering.md "How a call ends"):
 * after a connection any loss is V90M_END_LOST; a start-up that never
 * connected V90M_END_FAILED; retrains past the limit V90M_END_RETRAIN_FAILED;
 * V.8 with nothing in common V90M_END_NO_COMMON, as on the calling side ---- */

#define CUT_NEVER (-2)
/* the answerer's v90m_retrain in end_pair: accepted, refused (V90M_ESTATE) */
static int rt_taken, rt_refused;
/* an API caller and an API answerer back to back, each offering mods; from
 * cut_ms after the answerer's data first moves (-1: from the first sample,
 * CUT_NEVER: never) the answerer hears silence; retrain: the answerer asks for a
 * retrain each time its data moves again. The answerer's state and stats at
 * its end (or after secs). */
static void end_pair(unsigned c_mods, unsigned a_mods, int cut_ms, int retrain, int secs, v90m_state *sa,
                     v90m_stats *sx)
{
    static end_t cl, an;
    long k, cut = cut_ms == -1 ? 0 : -1;
    int16_t c_rx = 0, a_rx = 0;
    int was_moving = 0;
    end_init(&cl, V90M_ROLE_ORIGINATE, c_mods);
    end_init(&an, V90M_ROLE_ANSWER, a_mods);
    memset(sa, 0, sizeof *sa); memset(sx, 0, sizeof *sx);
    rt_taken = rt_refused = 0;
    if (cl.m && an.m) {
        for (k = 0; k < 8000L * secs; k++) {
            int16_t c_tx, a_tx, in = cut >= 0 && k >= cut ? 0 : a_rx;
            v90m_process_linear(cl.m, &c_rx, &c_tx, 1);
            v90m_process_linear(an.m, &in, &a_tx, 1);
            a_rx = c_tx; c_rx = a_tx;
            v90m_get_state(an.m, sa);
            if (cut < 0 && cut_ms >= 0 && sa->moving) cut = k + 8L * cut_ms;
            if (retrain && sa->moving && !was_moving) {
                int r = v90m_retrain(an.m);
                CHECK(r == V90M_OK || r == V90M_ESTATE);
                if (r == V90M_OK) rt_taken++; else rt_refused++;
            }
            was_moving = sa->moving;
            if (sa->end != V90M_END_NONE) break;
        }
        v90m_get_stats(an.m, sx);
    }
    v90m_destroy(cl.m); v90m_destroy(an.m); v90m_async_destroy(cl.a); v90m_async_destroy(an.a);
}

/* the x2 client (sim/x2call) and the library: from cut_ms into data mode the
 * library hears silence (CUT_NEVER: never); reneg_ms as x2call_cfg. The
 * answerer's state at the end, its stats, and whether retraining was ever
 * set while its data stood still in data mode. */
static void end_x2(int cut_ms, int reneg_ms, int secs, v90m_state *st, v90m_stats *sx, int *rt_stopped)
{
    static x2call_t x;
    static uint8_t down[64];
    x2call_cfg xc; v90m_cfg c;
    v90m_t *m; int err;
    long n, cut = -1;
    uint8_t rx = 0xff, tx;

    v90m_cfg_default(&c);
    c.modulations |= V90M_MOD_X2;
    c.getbit = ones_get; c.putbit = bits_put;
    *rt_stopped = 0;
    memset(st, 0, sizeof *st); memset(sx, 0, sizeof *sx);
    m = v90m_create(&c, &err);
    CHECK(m != NULL);
    if (!m) return;
    memset(&xc, 0, sizeof xc);
    xc.level = 3000; xc.max_index = 1; xc.up_mask = 0x03FE;
    xc.reneg_ms = reneg_ms; xc.reneg_index = 1; xc.reneg_mask = 0x03FE;
    xc.getbit = ones_get; xc.putbit = bits_put;
    x2call_init(&x, &xc);
    memset(down, 0x7f, sizeof down);
    for (n = 0; n < 8000L * secs; n++) {
        int16_t s;
        uint8_t in = cut >= 0 && n >= cut ? v90m_g711_encode(0, 0) : rx;
        v90m_process_g711(m, &in, &tx, 1);
        down[n & 63] = tx;
        s = x2call_tick(&x, down[(n - 30) & 63]);
        rx = v90m_g711_encode(0, (int16_t)(s / 2));
        v90m_get_state(m, st);
        if (cut < 0 && cut_ms >= 0 && st->moving) cut = n + 8L * cut_ms;
        if (st->connected && !st->moving && st->retraining) *rt_stopped = 1;
        if (st->end != V90M_END_NONE) break;
    }
    v90m_get_state(m, st);
    v90m_get_stats(m, sx);
    v90m_destroy(m);
}

/* ---- the V.34 transmit cap's status (v90m_get_v34_cap), box B's shape:
 * a simulated V.34 caller (sim/v34peer) on a mu-law line whose INFO1c
 * projects 28800 at 3200 and whose MP asks for 31200 (16-point, trellis,
 * non-linear, shaping and a precoder). Without V90M_OPT_V34_TX_CAP the
 * call runs at its ask, not capped; with it at the projection, capped.
 * Either way the projection and the ask are reported, and kept after the
 * end ---- */
static void test_v34_cap(void)
{
    int on;
    for (on = 0; on < 2; on++) {
        static v34peer_t p;
        static uint8_t down[64];
        v34peer_cfg pc; v90m_cfg c; v90m_state st; v90m_v34_cap vc, ve;
        v90m_t *m; int err;
        long n, data_at = -1;
        uint8_t rx = 0xff, tx;

        v90m_cfg_default(&c);
        if (on) c.modulations |= V90M_OPT_V34_TX_CAP;
        c.tx_level = 4000;          /* the caller's line estimate: 31200 (38.6-39.1 dB) */
        c.getbit = ones_get; c.putbit = bits_put;
        m = v90m_create(&c, &err);
        CHECK(m != NULL);
        if (!m) return;
        memset(&vc, 0, sizeof vc);
        v34peer_default(&pc, 3000);
        pc.dx.getbit = ones_get; pc.dx.putbit = bits_put;
        pc.p2.max_rate[4] = 12; pc.p2.max_rate[3] = 0;      /* INFO1c: 28800 at 3200, its rate */
        pc.dx.max_rx_rate = 31200;
        pc.dx.ask_16pt = 1; pc.dx.ask_trellis = 2; pc.dx.ask_nonlinear = 1; pc.dx.ask_shaping = 1;
        pc.dx.ask_h[0][0] = 3277; pc.dx.ask_h[0][1] = -1638; pc.dx.ask_h[1][0] = -819;
        v34peer_init(&p, &pc);
        memset(down, 0xff, sizeof down);
        for (n = 0; n < 8000L * 30; n++) {
            int16_t s;
            v90m_process_g711(m, &rx, &tx, 1);
            down[n & 63] = tx;
            s = v34peer_tick(&p, (int16_t)(v90m_g711_decode(0, down[(n - 30) & 63]) / 2));
            rx = v90m_g711_encode(0, (int16_t)(s / 2));
            if ((n & 63) == 0) {
                v90m_get_state(m, &st);
                if (st.moving && data_at < 0) data_at = n;
                if (data_at >= 0 && n >= data_at + 8000) {
                    v90m_get_v34_cap(m, &vc);
                    CHECK_EQ_I(v90m_cleardown(m), V90M_OK);
                    data_at = -2;
                }
                if (st.end != V90M_END_NONE) break;
            }
        }
        v90m_get_state(m, &st);
        v90m_get_v34_cap(m, &ve);
        printf("  V.34 cap %s, box B's shape: %s %d bit/s to it; projection %d, its MP %d, capped %d\n",
               on ? "on" : "off", st.modulation == V90M_CONN_V34 ? "V.34" : "?", st.tx_bps,
               vc.proj_bps, vc.ask_bps, vc.capped);
        CHECK_EQ_I(data_at, -2);
        CHECK_EQ_I(st.modulation, V90M_CONN_V34); CHECK_EQ_I(st.tx_bps, on ? 28800 : 31200);
        CHECK_EQ_I(vc.proj_bps, 28800); CHECK_EQ_I(vc.ask_bps, 31200); CHECK_EQ_I(vc.capped, on);
        CHECK_EQ_I(st.end, V90M_END_CLEARDOWN_OURS);
        CHECK_EQ_I(ve.proj_bps, vc.proj_bps); CHECK_EQ_I(ve.ask_bps, vc.ask_bps); CHECK_EQ_I(ve.capped, vc.capped);
        CHECK_EQ_I(v90m_reset(m, &c), V90M_OK);               /* until v90m_reset */
        v90m_get_v34_cap(m, &ve);
        CHECK_EQ_I(ve.proj_bps, 0); CHECK_EQ_I(ve.ask_bps, 0); CHECK_EQ_I(ve.capped, 0);
        v90m_destroy(m);
    }
}

static void test_end_codes(void)
{
    static const struct { unsigned mods; const char *what; } lost[] = {
        { V90M_MOD_V22, "V.22bis" }, { V90M_MOD_V34, "V.34" }, { V90M_MOD_V90 | V90M_MOD_V34, "V.90" },
        { V90M_MOD_V21, "V.21" }, { V90M_MOD_V32BIS, "V.32bis" },
        { V90M_MOD_V92 | V90M_MOD_V90 | V90M_MOD_V34, "V.92" },
    };
    v90m_state st; v90m_stats sx;
    int k, rt_stopped;

    /* the line goes silent 2 s into data mode: the connection was lost */
    for (k = 0; k < (int)(sizeof lost / sizeof lost[0]); k++) {
        end_pair(lost[k].mods, lost[k].mods, 2000, 0, 90, &st, &sx);
        printf("  %s, the line silent 2 s into data mode: answerer end %d\n", lost[k].what, (int)st.end);
        CHECK_EQ_I(st.end, V90M_END_LOST);
    }
    end_x2(2000, 0, 30, &st, &sx, &rt_stopped);
    printf("  x2, the line silent 2 s into data mode: end %d\n", (int)st.end);
    CHECK_EQ_I(st.end, V90M_END_LOST);

    /* nothing but silence from the first sample: no connection was made */
    end_pair(V90M_MOD_V90 | V90M_MOD_V34 | V90M_MOD_V22, V90M_MOD_ALL_DEFAULT, -1, 0, 90, &st, &sx);
    printf("  silence from the start: answerer end %d\n", (int)st.end);
    CHECK_EQ_I(st.end, V90M_END_FAILED);

    /* V.90 and V.92: we retrain each time the data moves: the fourth in a
     * row is past the limit, and v90m_retrain refuses it (V90M_ESTATE), as
     * on the calling side; the call stays in data mode */
    for (k = 0; k < 2; k++) {
        unsigned mods = k ? V90M_MOD_V92 | V90M_MOD_V90 | V90M_MOD_V34 : V90M_MOD_V90 | V90M_MOD_V34;
        end_pair(mods, mods, CUT_NEVER, 1, 75, &st, &sx);
        printf("  %s, a retrain each time the data moves: %d taken, %d refused; answerer end %d, moving %d, %u retrains\n",
               k ? "V.92" : "V.90", rt_taken, rt_refused, (int)st.end, st.moving, sx.retrains);
        CHECK_EQ_I(rt_taken, 3); CHECK_EQ_I(rt_refused, 1);
        CHECK_EQ_I(st.end, V90M_END_NONE); CHECK_EQ_I(st.moving, 1); CHECK_EQ_I(sx.retrains, 3);
    }
    /* ... and one into a line gone silent as we ask: it never gets back to data mode */
    end_pair(V90M_MOD_V90 | V90M_MOD_V34, V90M_MOD_V90 | V90M_MOD_V34, 0, 1, 90, &st, &sx);
    printf("  V.90, our retrain into a silent line: answerer end %d after %u retrains\n", (int)st.end, sx.retrains);
    CHECK_EQ_I(st.end, V90M_END_RETRAIN_FAILED);
    CHECK_EQ_I(sx.retrains, 1);

    /* V.8 with nothing in common (the calling side's own case, test_orig) */
    end_pair(V90M_MOD_V21, V90M_MOD_V22, CUT_NEVER, 0, 30, &st, &sx);
    printf("  V.8, nothing in common: answerer end %d\n", (int)st.end);
    CHECK_EQ_I(st.end, V90M_END_NO_COMMON);

    /* x2: the client's rate change 3 s into data mode is a renegotiation,
     * not a retrain */
    end_x2(CUT_NEVER, 3000, 20, &st, &sx, &rt_stopped);
    printf("  x2, the client's rate change: retraining while stopped %d, renegotiations %u, end %d\n",
           rt_stopped, sx.renegotiations, (int)st.end);
    CHECK_EQ_I(rt_stopped, 0);
    CHECK_EQ_I(sx.renegotiations, 1);
}

/* ---- callbacks (docs/api.md "Callbacks"): what one may do to its own modem ---- */
enum { CB_RESET = 1, CB_DESTROY, CB_CLEARDOWN };
typedef struct {
    v90m_t *m; int what; int rc; int fired; long at;
    int ev[NEV]; int n_ev;
} cb_t;
static void cb_event(void *u, v90m_event ev)
{
    cb_t *c = u;
    if (c->n_ev < NEV) c->ev[c->n_ev] = (int)ev;
    c->n_ev++;
    if (c->fired) return;
    if (c->what == CB_RESET && ev == V90M_EV_ENDED) {
        v90m_cfg o; v90m_cfg_default(&o); o.role = V90M_ROLE_ORIGINATE; o.on_event = cb_event; o.user = c;
        c->rc = v90m_reset(c->m, &o); c->fired = 1;
    } else if (c->what == CB_DESTROY && ev == V90M_EV_ENDED) {
        v90m_destroy(c->m); c->fired = 1;
    } else if (c->what == CB_CLEARDOWN && ev == V90M_EV_DATA_MOVING) {
        c->rc = v90m_cleardown(c->m); c->fired = 1;
    }
}

/* an answerer hearing silence, in blocks of blk (law: 0 mu-law, 1 A-law,
 * 2 linear), until it ends or up to `upto` samples; the samples done */
static long cb_silence(cb_t *c, int law, int blk, long upto, uint8_t *tx8, int16_t *tx16, int *rc)
{
    static uint8_t sil[2][4000]; static const int16_t rx16[4000] = { 0 };
    long k = 0;
    v90m_state st;
    memset(sil[0], 0xFF, sizeof sil[0]); memset(sil[1], 0xD5, sizeof sil[1]);
    *rc = V90M_OK;
    while (k < upto && !c->fired) {
        int b = upto - k < blk ? (int)(upto - k) : blk;
        *rc = law == 2 ? v90m_process_linear(c->m, rx16, tx16, (size_t)b) : v90m_process_g711(c->m, sil[law], tx8, (size_t)b);
        k += b;
        if (c->fired || *rc != V90M_OK) break;
        v90m_get_state(c->m, &st);
        if (st.end != V90M_END_NONE) break;
    }
    return k;
}

static int all_is(const uint8_t *p, size_t n, uint8_t v) { size_t i; for (i = 0; i < n; i++) if (p[i] != v) return 0; return 1; }
static int all_zero(const int16_t *p, size_t n) { size_t i; for (i = 0; i < n; i++) if (p[i]) return 0; return 1; }

static void test_callbacks(void)
{
    static union { v90m_align a; uint8_t b[V90M_MEM_SIZE]; } mem;
    static uint8_t tx8[4000]; static int16_t tx16[4000];
    int law, err, rc;
    for (law = 0; law < 3; law++) {
        static cb_t c;
        v90m_cfg cfg; v90m_state st;
        long k_end, k;
        int owned = law != 2, rc_reset;
        /* reset from the callback at the end: refused, the modem as it was */
        memset(&c, 0, sizeof c);
        v90m_cfg_default(&cfg); cfg.alaw = law == 1; cfg.on_event = cb_event; cfg.user = &c;
        c.what = CB_RESET;
        c.m = owned ? v90m_create(&cfg, &err) : v90m_init(mem.b, sizeof mem.b, &cfg, &err);
        CHECK(c.m != NULL);
        if (!c.m) continue;
        k_end = cb_silence(&c, law, 1, 8000L * 200, tx8, tx16, &rc);
        v90m_get_state(c.m, &st);
        CHECK_EQ_I(c.fired, 1);
        CHECK_EQ_I(c.rc, V90M_ESTATE);
        CHECK_EQ_I(st.end, V90M_END_FAILED);
        rc_reset = c.rc;
        v90m_destroy(c.m);
        if (law == 0) {
            /* the same in blocks of 4000: the rest of the block runs on the
             * answerer, which a reset to the calling role would have replaced */
            memset(&c, 0, sizeof c); c.what = CB_RESET;
            c.m = v90m_create(&cfg, &err);
            CHECK(c.m != NULL);
            if (!c.m) continue;
            cb_silence(&c, law, 4000, 8000L * 200, tx8, tx16, &rc);
            if (rc == V90M_OK && c.fired) rc = v90m_process_g711(c.m, tx8, tx8, 4000);
            v90m_get_state(c.m, &st);
            CHECK_EQ_I(c.rc, V90M_ESTATE); CHECK_EQ_I(rc, V90M_OK); CHECK_EQ_I(st.end, V90M_END_FAILED);
            v90m_destroy(c.m);
        }
        /* destroy from the callback at the end, in the middle of a block of
         * 1000: the block finishes in silence, the modem freed when owned */
        memset(&c, 0, sizeof c);
        c.what = CB_DESTROY;
        c.m = owned ? v90m_create(&cfg, &err) : v90m_init(mem.b, sizeof mem.b, &cfg, &err);
        CHECK(c.m != NULL);
        if (!c.m) continue;
        k = cb_silence(&c, law, 4000, k_end - 500, tx8, tx16, &rc);
        CHECK_EQ_I(c.fired, 0);
        CHECK(k == k_end - 500);
        memset(tx8, 0x55, sizeof tx8); memset(tx16, 0x55, sizeof tx16);
        k = cb_silence(&c, law, 1000, 1000, tx8, tx16, &rc);
        CHECK_EQ_I(c.fired, 1);
        CHECK_EQ_I(rc, V90M_OK);
        if (law == 2) CHECK(all_zero(tx16 + 500, 500));
        else CHECK(all_is(tx8 + 500, 500, law ? 0xD5 : 0xFF));
        CHECK_EQ_I(c.n_ev, 1);                      /* ENDED only (test_destroy_calling has an event to lose) */
        printf("  %s: reset from the callback %d at sample %ld; destroy from it, the rest of the block %s\n",
               law == 2 ? "linear, caller's memory" : law ? "A-law" : "mu-law", rc_reset, k_end,
               law == 2 ? (all_zero(tx16 + 500, 500) ? "silent" : "not silent")
                        : (all_is(tx8 + 500, 500, law ? 0xD5 : 0xFF) ? "silent" : "not silent"));
    }
}

/* destroy from a callback of the calling role: from on_event (an event
 * with a successor in the same sample, which must not arrive), from getbit
 * and from putbit, the caller run through v90m_process_lin_rx in blocks of
 * 160. A V.22 call to an API answerer; 2 s into data mode the caller hears
 * silence, so the call ends. */
enum { DX_NONE, DX_EVENT, DX_GETBIT, DX_PUTBIT };
typedef struct {
    v90m_t *m; v90m_async_t *a;
    int mode, at_ev, moving, dead;
    long sample, ev_sample[NEV], bits, bits_after;
    int ev[NEV], n_ev, ev_after;
} dx_t;
static void dx_event(void *u, v90m_event ev)
{
    dx_t *d = u;
    if (d->dead) { d->ev_after++; return; }
    if (d->n_ev < NEV) { d->ev[d->n_ev] = (int)ev; d->ev_sample[d->n_ev] = d->sample; }
    d->n_ev++;
    if (ev == V90M_EV_DATA_MOVING) d->moving = 1;
    if (d->mode == DX_EVENT && d->n_ev == d->at_ev) { v90m_destroy(d->m); d->dead = 1; }
}
static void dx_bit(dx_t *d, int mode)
{
    if (d->dead) { d->bits_after++; return; }
    if (d->moving && d->mode == mode && ++d->bits == 1000) { v90m_destroy(d->m); d->dead = 1; }
}
static int dx_get(void *u) { dx_t *d = u; dx_bit(d, DX_GETBIT); return v90m_async_getbit(d->a); }
static void dx_put(void *u, int b) { dx_t *d = u; dx_bit(d, DX_PUTBIT); v90m_async_putbit(d->a, b); }

/* the call; blk 1 numbers each event's sample. The caller's last
 * v90m_process_lin_rx return code. */
static int dx_call(dx_t *d, int mode, int at_ev, int blk)
{
    static end_t an;
    static int16_t c_rx[160], a_rx[160], a_tx[160]; static uint8_t c_tx[160];
    v90m_cfg c; int err, i, rc = V90M_OK;
    long k, cut = -1;
    memset(d, 0, sizeof *d);
    d->mode = mode; d->at_ev = at_ev;
    d->a = v90m_async_create(&err);
    v90m_cfg_default(&c);
    c.role = V90M_ROLE_ORIGINATE; c.modulations = V90M_MOD_V22 | V90M_MOD_V21;
    c.getbit = dx_get; c.putbit = dx_put; c.on_event = dx_event; c.user = d;
    d->m = v90m_create(&c, &err);
    end_init(&an, V90M_ROLE_ANSWER, V90M_MOD_V22 | V90M_MOD_V21);
    CHECK(d->m != NULL && d->a != NULL);
    memset(c_rx, 0, sizeof c_rx); memset(a_rx, 0, sizeof a_rx);
    for (k = 0; k < 8000L * 20 && d->m && !d->dead; k += blk) {
        for (i = 0; i < blk; i++) if (cut >= 0 && k + i >= cut) c_rx[i] = 0;
        d->sample = k;
        rc = v90m_process_lin_rx(d->m, c_rx, c_tx, (size_t)blk);
        if (d->dead) break;
        for (i = 0; i < blk; i++) a_rx[i] = v90m_g711_decode(0, c_tx[i]);
        v90m_process_linear(an.m, a_rx, a_tx, (size_t)blk);
        memcpy(c_rx, a_tx, sizeof c_rx[0] * (size_t)blk);
        if (cut < 0 && d->moving) cut = k + 8000L * 2;
        if (d->n_ev > 0 && d->ev[d->n_ev - 1] == V90M_EV_ENDED) break;
    }
    if (!d->dead) v90m_destroy(d->m);
    v90m_destroy(an.m); v90m_async_destroy(an.a); v90m_async_destroy(d->a);
    return rc;
}

static void test_destroy_calling(void)
{
    static dx_t d;
    int i, pair = -1, rc;
    /* which event has a successor in its own sample */
    dx_call(&d, DX_NONE, 0, 1);
    CHECK(d.n_ev >= 3);
    CHECK_EQ_I(d.ev[d.n_ev - 1], V90M_EV_ENDED);
    for (i = 0; i + 1 < d.n_ev && i + 1 < NEV; i++)
        if (d.ev_sample[i + 1] == d.ev_sample[i]) { pair = i; break; }
    CHECK(pair >= 0);
    if (pair < 0) return;
    printf("  calling role, destroy from callbacks: events %d and %d come in one sample\n", d.ev[pair], d.ev[pair + 1]);
    /* destroy on the first of the two: the second never arrives */
    rc = dx_call(&d, DX_EVENT, pair + 1, 160);
    CHECK_EQ_I(d.dead, 1); CHECK_EQ_I(rc, V90M_OK);
    CHECK_EQ_I(d.n_ev, pair + 1);
    CHECK_EQ_I(d.ev_after, 0);
    /* from getbit and from putbit, in data mode: getbit and putbit may still
     * be called until the sample ends, but no event */
    rc = dx_call(&d, DX_GETBIT, 0, 160);
    CHECK_EQ_I(d.dead, 1); CHECK_EQ_I(rc, V90M_OK); CHECK_EQ_I(d.ev_after, 0);
    CHECK(d.bits_after < 16);
    rc = dx_call(&d, DX_PUTBIT, 0, 160);
    CHECK_EQ_I(d.dead, 1); CHECK_EQ_I(rc, V90M_OK); CHECK_EQ_I(d.ev_after, 0);
    CHECK(d.bits_after < 16);
}

/* one V.90 call, the answerer in blocks of 1, 160 and 4000 samples (a line
 * delay of 4000 one way); its callback clears down when the data moves */
static void test_block_sizes(void)
{
    static const int blk[3] = { 1, 160, 4000 };
    static int16_t line[4000], up[4000], down[4000];
    uint32_t hash[3]; int n_ev[3], ev[3][NEV]; v90m_state st[3];
    int j, i, f, err, rc_cd[3];
    for (j = 0; j < 3; j++) {
        static end_t cl; static cb_t c;
        v90m_cfg cfg;
        end_init(&cl, V90M_ROLE_ORIGINATE, V90M_MOD_V90 | V90M_MOD_V34);
        memset(&c, 0, sizeof c); c.what = CB_CLEARDOWN; c.rc = 99;
        v90m_cfg_default(&cfg); cfg.modulations = V90M_MOD_V90 | V90M_MOD_V34; cfg.on_event = cb_event; cfg.user = &c;
        cfg.getbit = ones_get; cfg.putbit = bits_put;
        c.m = v90m_create(&cfg, &err);
        CHECK(c.m != NULL && cl.m != NULL);
        memset(line, 0, sizeof line);
        hash[j] = 2166136261u;
        memset(&st[j], 0, sizeof st[j]);
        for (f = 0; f < 2 * 60 && c.m && cl.m; f++) {
            v90m_process_linear(cl.m, line, up, 4000);
            for (i = 0; i < 4000; i += blk[j]) v90m_process_linear(c.m, up + i, down + i, (size_t)blk[j]);
            memcpy(line, down, sizeof line);
            hash[j] = fnv(hash[j], down, sizeof down);
            v90m_get_state(c.m, &st[j]);
            if (st[j].end != V90M_END_NONE) break;
        }
        rc_cd[j] = c.rc; n_ev[j] = c.n_ev; memcpy(ev[j], c.ev, sizeof ev[j]);
        v90m_destroy(c.m); v90m_destroy(cl.m); v90m_async_destroy(cl.a);
    }
    printf("  V.90, the answerer in blocks of 1, 160, 4000: end %d %d %d, %d events, cleardown from the callback %d, samples %s\n",
           (int)st[0].end, (int)st[1].end, (int)st[2].end, n_ev[0], rc_cd[0],
           hash[1] == hash[0] && hash[2] == hash[0] ? "the same" : "different");
    CHECK_EQ_I(rc_cd[0], V90M_OK);
    CHECK_EQ_I(st[0].end, V90M_END_CLEARDOWN_OURS);
    CHECK_EQ_I(hash[1], hash[0]); CHECK_EQ_I(hash[2], hash[0]);
    CHECK(n_ev[1] == n_ev[0] && n_ev[2] == n_ev[0] && !memcmp(ev[1], ev[0], sizeof ev[0]) && !memcmp(ev[2], ev[0], sizeof ev[0]));
    CHECK_EQ_I(rc_cd[1], V90M_OK); CHECK_EQ_I(rc_cd[2], V90M_OK);
}

/* ---- NULL (docs/api.md "NULL"): every object pointer is checked but the
 * per-bit functions' ---- */
static void test_null(void)
{
    static union { v90m_align a; uint8_t b[V90M_MEM_SIZE]; } mem;
    v90m_cfg c; v90m_ec_cfg ec; v90m_state st; v90m_stats sx; v90m_ec_status es;
    v90m_t *m; uint8_t b[4] = { 1, 2, 3, 4 }; int err, opt = 7, len = 7;
    v90m_cfg_default(NULL); v90m_ec_cfg_default(NULL, 1);
    v90m_cfg_default(&c); v90m_ec_cfg_default(&ec, 1);
    CHECK_EQ_I(v90m_reset(NULL, &c), V90M_EINVAL);
    CHECK_EQ_I(v90m_retrain(NULL), V90M_EINVAL);
    CHECK_EQ_I(v90m_cleardown(NULL), V90M_EINVAL);
    v90m_get_state(NULL, &st); v90m_get_stats(NULL, &sx);
    m = v90m_init(mem.b, sizeof mem.b, &c, &err);
    v90m_get_state(m, NULL); v90m_get_stats(m, NULL);
    v90m_destroy(m);
    v90m_async_reset(NULL);
    CHECK(v90m_async_write(NULL, b, 4) == 0); CHECK(v90m_async_read(NULL, b, 4) == 0);
    CHECK(v90m_async_tx_pending(NULL) == 0); CHECK(v90m_async_frame_errors(NULL) == 0);
    v90m_ec_tick(NULL, 1); v90m_ec_line_stopped(NULL); v90m_ec_line_restored(NULL);
    v90m_ec_release(NULL); v90m_ec_abort(NULL); v90m_ec_get_status(NULL, &es);
    CHECK(v90m_ec_write(NULL, b, 4) == 0); CHECK(v90m_ec_write_space(NULL) == 0);
    CHECK_EQ_I(v90m_ec_read(NULL, b, 4), 0); CHECK(v90m_ec_read_avail(NULL) == 0);
    /* yes or no: the answer that ends a wait for it (idle, not busy) */
    CHECK_EQ_I(v90m_ec_tx_idle(NULL), 1); CHECK_EQ_I(v90m_ec_tx_busy(NULL), 0);
    CHECK_EQ_I(v90m_ec_send_break(NULL, V90M_BRK_DESTRUCTIVE_EXPEDITED, 1), V90M_EINVAL);
    CHECK_EQ_I(v90m_ec_get_break(NULL, &opt, &len), 0);
    CHECK_EQ_I(v90m_ec_state(NULL), V90M_EINVAL);
    CHECK_EQ_I(v90m_ec_reset(NULL, &ec), V90M_EINVAL);    /* last: crashed before */
}

/* ---- configuration ranges (include/v90modem.h, next to each field) ---- */
/* an API caller at c_level and an API answerer at the highest transmit
 * level, back to back: 1 when both reach data mode within secs */
static int lvl_pair(unsigned mods, int alaw, int c_level, int secs, v90m_state *sc, v90m_state *sa)
{
    static end_t e[2];
    long k; int j, ok = 0;
    int16_t c_rx = 0, a_rx = 0;
    for (j = 0; j < 2; j++) {
        v90m_cfg c; int err;
        memset(&e[j], 0, sizeof e[j]);
        e[j].a = v90m_async_create(&err);
        v90m_cfg_default(&c);
        c.role = j ? V90M_ROLE_ANSWER : V90M_ROLE_ORIGINATE; c.modulations = mods; c.alaw = alaw;
        c.tx_level = j ? V90M_TX_LEVEL_MAX : c_level;
        c.getbit = end_get; c.putbit = end_put; c.on_event = end_event; c.user = &e[j];
        e[j].m = v90m_create(&c, &err);
        CHECK(e[j].m != NULL);
    }
    memset(sc, 0, sizeof *sc); memset(sa, 0, sizeof *sa);
    for (k = 0; e[0].m && e[1].m && k < 8000L * secs; k++) {
        int16_t c_tx, a_tx;
        v90m_process_linear(e[0].m, &c_rx, &c_tx, 1);
        v90m_process_linear(e[1].m, &a_rx, &a_tx, 1);
        a_rx = c_tx; c_rx = a_tx;
        if ((k & 255) == 0) {
            v90m_get_state(e[0].m, sc); v90m_get_state(e[1].m, sa);
            if (sc->moving && sa->moving) { ok = 1; break; }
            if (sc->end || sa->end) break;
        }
    }
    for (j = 0; j < 2; j++) { v90m_destroy(e[j].m); v90m_async_destroy(e[j].a); }
    return ok;
}

static void test_cfg_ranges(void)
{
    static union { v90m_align a; uint8_t b[V90M_EC_MEM_SIZE]; } ecmem;
    /* (a calling V.90 modem's V.34 upstream clips at the top: some tens of
     * samples a call over full scale at 15360 and at 16384. At 16384 on a
     * mu-law line its B1 failed when the answerer picked 26400 up, up to
     * 0.5.0; since 0.6.0's start-up (Task 21b) it picks 24000 and connects:
     * luck of the measurement, so 15360 stays the level checked) */
    static const struct { unsigned mods; int alaw, c_level; const char *what; } lvl[] = {
        { V90M_MOD_V21, 0, 16384, "V.21" }, { V90M_MOD_V22, 0, 16384, "V.22bis" },
        { V90M_MOD_V32BIS, 0, 16384, "V.32bis" }, { V90M_MOD_V34, 0, 16384, "V.34" },
        { V90M_MOD_V90 | V90M_MOD_V34, 0, 15360, "V.90" }, { V90M_MOD_V90 | V90M_MOD_V34, 1, 16384, "V.90 A-law" },
    };
    v90m_cfg c, bad; v90m_t *m; v90m_ec_cfg ec, eb; v90m_ec_t *e; v90m_state sc, sa;
    int err, k, j;

    /* tx_level: 0..V90M_TX_LEVEL_MAX */
    CHECK_EQ_I(V90M_TX_LEVEL_MAX, 16384);
    v90m_cfg_default(&c);
    for (j = 0; j < 2; j++) {
        c.role = j ? V90M_ROLE_ORIGINATE : V90M_ROLE_ANSWER;
        bad = c; bad.tx_level = INT_MAX;  CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.tx_level = 16385;    CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.tx_level = 16384;    m = v90m_create(&bad, &err); CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK); v90m_destroy(m);
        bad = c; bad.tx_level = 0;        m = v90m_create(&bad, &err); CHECK(m != NULL); v90m_destroy(m);
    }
    /* ... at which every modulation connects */
    for (k = 0; k < (int)(sizeof lvl / sizeof lvl[0]); k++) {
        int ok = lvl_pair(lvl[k].mods, lvl[k].alaw, lvl[k].c_level, 40, &sc, &sa);
        printf("  tx_level %d (the caller %d), %s back to back: %s (%d / %d bit/s)\n", V90M_TX_LEVEL_MAX, lvl[k].c_level,
               lvl[k].what, ok ? "data mode" : "no data mode", sa.tx_bps, sa.rx_bps);
        CHECK(ok);
    }
    {
        /* V.22 at 1200 bit/s: the answerer at 16384, a V.22 caller (sim) */
        static call_t k; v90m_cfg c2; int16_t l[160]; int f;
        call_init(&k);
        v90m_destroy(k.m);
        v90m_cfg_default(&c2); c2.modulations = V90M_MOD_V22 | V90M_MOD_V21; c2.tx_level = V90M_TX_LEVEL_MAX;
        c2.getbit = async_get; c2.putbit = async_put; c2.on_event = on_event; c2.user = &k;
        k.m = v90m_create(&c2, &err);
        callpeer_init(&k.c, 1, V8_MOD_V22 | V8_MOD_V21, 0, 3000);
        memset(l, 0, sizeof l);
        for (f = 0; f < 50 * 15 && k.m; f++) call_run(&k, l, 160, 160);
        v90m_get_state(k.m, &sa);
        printf("  tx_level %d, V.22 (a caller without 2400): %s %d bit/s\n", V90M_TX_LEVEL_MAX,
               sa.modulation == V90M_CONN_V22 ? "V.22" : "?", sa.tx_bps);
        CHECK_EQ_I(sa.connected, 1); CHECK_EQ_I(sa.modulation, V90M_CONN_V22); CHECK_EQ_I(sa.tx_bps, 1200);
        v90m_destroy(k.m); v90m_async_destroy(k.a);
    }
    {
        /* the mu-law V.90 caller at 16384 too: clipped, not wrapped; the call
         * connects (since Task 21b: the answerer picks 24000 up; it picked
         * 26400 before and B1 failed) or ends with a defined end code. With
         * the upstream at 3429 (0.9.0) it ends (end 1); the A-law pair above
         * connects at 36000 / 24000 there (56000 / 28800 at 3200) */
        int ok = lvl_pair(V90M_MOD_V90 | V90M_MOD_V34, 0, 16384, 40, &sc, &sa);
        printf("  tx_level %d both, V.90 back to back: %s, answerer end %d\n", V90M_TX_LEVEL_MAX,
               ok ? "data mode" : "no data mode", (int)sa.end);
        CHECK(ok || sa.end != V90M_END_NONE || sc.end != V90M_END_NONE);
    }
    /* x2, K56flex: an upstream ceiling under 2400 leaves the client no rate */
    for (j = 0; j < 2; j++) {
        v90m_cfg_default(&c); c.modulations = V90M_MOD_V34 | (j ? V90M_MOD_K56 : V90M_MOD_X2);
        bad = c; bad.max_up_bps = 2399; CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.max_up_bps = 1;    CHECK(v90m_create(&bad, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        bad = c; bad.max_up_bps = 2400; m = v90m_create(&bad, &err); CHECK(m != NULL); v90m_destroy(m);
        bad = c; bad.max_up_bps = 0;    m = v90m_create(&bad, &err); CHECK(m != NULL); v90m_destroy(m);
    }
    /* Bell 212A answering only with V.22 (calling: on its own too) */
    v90m_cfg_default(&c);
    c.modulations = V90M_MOD_BELL212A;                  CHECK(v90m_create(&c, &err) == NULL); CHECK_EQ_I(err, V90M_ENOTSUP);
    c.modulations = V90M_MOD_BELL212A | V90M_MOD_V21;   CHECK(v90m_create(&c, &err) == NULL); CHECK_EQ_I(err, V90M_ENOTSUP);
    c.role = V90M_ROLE_ORIGINATE; c.modulations = V90M_MOD_BELL212A;
    m = v90m_create(&c, &err); CHECK(m != NULL); v90m_destroy(m);

    /* V.42: each value out of range, through create, init and reset */
    v90m_ec_cfg_default(&ec, 1);
    e = v90m_ec_create(&ec, &err); CHECK(e != NULL);
    for (k = 0; ; k++) {
        v90m_ec_t *x; int r;
        eb = ec;
        switch (k) {
        case 0: eb.comp_policy = 3; break;
        case 1: eb.comp_policy = -1; break;
        case 2: eb.establish_ms = -1; break;
        case 3: eb.lapm.t403_ms = -1; break;
        case 4: eb.lapm.v42bis_p1 = 4096; break;
        case 5: eb.lapm.v42bis_p1 = 2049; break;
        case 6: eb.lapm.v42bis_p1 = 511; break;
        case 7: eb.lapm.v42bis_p2 = 5; break;
        case 8: eb.lapm.v42bis_p2 = 251; break;
        case 9: eb.originator = 2; break;
        case 10: eb.detect = -1; break;
        case 11: eb.fallback = 2; break;
        case 12: eb.t400_ms = -1; break;
        case 13: eb.lapm.use_xid = 2; break;
        case 14: eb.lapm.k_tx = 0; break;
        case 15: eb.lapm.k_tx = 33; break;
        case 16: eb.lapm.k_rx = 128; break;
        case 17: eb.lapm.n401_tx = 257; break;
        case 18: eb.lapm.n401_rx = 0; break;
        case 19: eb.lapm.fcs32 = 2; break;
        case 20: eb.lapm.v42bis_tx = 2; break;
        case 21: eb.lapm.v44_rx = -1; break;
        case 22: eb.lapm.v44_p1_tx = 2049; break;
        case 23: eb.lapm.v44_p1_rx = 255; break;
        case 24: eb.lapm.v44_p2_tx = 31; break;
        case 25: eb.lapm.v44_p2_rx = 256; break;
        case 26: eb.lapm.v44_p3_tx = 8193; break;   /* 4097 before 0.8.0 (MNP-C4) */
        case 27: eb.lapm.v44_p3_rx = 511; break;
        case 28: eb.lapm.t401_ms = 0; break;
        case 29: eb.lapm.n400 = 0; break;
        case 30: eb.lapm.v42bis_rx = 2; break;
        case 31: eb.lapm.v44_tx = 2; break;
        default: break;
        }
        if (k > 31) break;
        err = 99; x = v90m_ec_create(&eb, &err);
        r = err; v90m_ec_destroy(x);
        if (x != NULL || r != V90M_EINVAL) printf("  V.42 value %d accepted by create\n", k);
        CHECK(x == NULL); CHECK_EQ_I(r, V90M_EINVAL);
        err = 99; CHECK(v90m_ec_init(ecmem.b, sizeof ecmem.b, &eb, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
        if (e) CHECK_EQ_I(v90m_ec_reset(e, &eb), V90M_EINVAL);
    }
    /* the edges themselves are fine */
    eb = ec; eb.lapm.v42bis_p1 = 2048; eb.lapm.v42bis_p2 = 250; eb.lapm.k_tx = 32; eb.lapm.k_rx = 127;
    eb.lapm.n401_tx = eb.lapm.n401_rx = 256; eb.establish_ms = 0; eb.t400_ms = 0;
    eb.lapm.v44_p1_tx = 2048; eb.lapm.v44_p3_rx = 8192; eb.lapm.v44_p2_tx = 255;
    if (e) CHECK_EQ_I(v90m_ec_reset(e, &eb), V90M_OK);
    eb = ec; eb.lapm.v42bis_p1 = 512; eb.lapm.v42bis_p2 = 6; eb.lapm.k_tx = 1; eb.lapm.n401_tx = 1;
    eb.lapm.v44_p1_rx = 256; eb.lapm.v44_p2_rx = 32; eb.lapm.v44_p3_tx = 512; eb.lapm.t401_ms = 1; eb.lapm.n400 = 1;
    if (e) CHECK_EQ_I(v90m_ec_reset(e, &eb), V90M_OK);
    /* a break option V.42 12.3.1 does not define */
    if (e) {
        CHECK_EQ_I(v90m_ec_send_break(e, 0x80, 10), V90M_EINVAL);
        CHECK_EQ_I(v90m_ec_send_break(e, 0x01, 10), V90M_EINVAL);
        CHECK_EQ_I(v90m_ec_send_break(e, V90M_BRK_NONDESTRUCTIVE_INSEQ, 10), V90M_ESTATE);   /* valid, not up */
    }
    v90m_ec_destroy(e);
}

/* V.22bis, connected, then the line carries a steady tone at the receive
 * carrier (1200 Hz for the answerer, 2400 for the caller; second run 5 Hz off):
 * it looks like S1 for as long as it lasts. The wait for the end of an S1 is
 * bounded (1 s), the retrains it asks for are counted, and the call ends
 * LOST within 30 s, on both sides. */
static void test_v22_s1_tone(void)
{
    int run;
    for (run = 0; run < 2; run++) {
        static end_t cl, an;
        v90m_state sc, sa;
        int16_t c_rx = 0, a_rx = 0;
        int k, t_tone = 8000 * 8, t_a = -1, t_c = -1;
        double pa = 0, pc = 0;
        end_init(&cl, V90M_ROLE_ORIGINATE, V90M_MOD_V22 | V90M_MOD_V21);
        end_init(&an, V90M_ROLE_ANSWER, V90M_MOD_V22 | V90M_MOD_V21);
        for (k = 0; k < 8000 * 60 && (t_a < 0 || t_c < 0); k++) {
            int16_t c_tx, a_tx;
            v90m_process_linear(cl.m, &c_rx, &c_tx, 1);
            v90m_process_linear(an.m, &a_rx, &a_tx, 1);
            a_rx = c_tx; c_rx = a_tx;
            if (k >= t_tone) {
                a_rx = (int16_t)lrint(3000.0 * sin(pa)); pa += 2.0 * 3.14159265358979 * (1200 + 5 * run) / 8000.0;
                c_rx = (int16_t)lrint(3000.0 * sin(pc)); pc += 2.0 * 3.14159265358979 * (2400 + 5 * run) / 8000.0;
            }
            if (k == t_tone - 1) {
                v90m_get_state(cl.m, &sc); v90m_get_state(an.m, &sa);
                CHECK_EQ_I(sc.connected, 1); CHECK_EQ_I(sa.connected, 1);
            }
            if (t_a < 0 && k >= t_tone) { v90m_get_state(an.m, &sa); if (sa.end != V90M_END_NONE) t_a = k; }
            if (t_c < 0 && k >= t_tone) { v90m_get_state(cl.m, &sc); if (sc.end != V90M_END_NONE) t_c = k; }
        }
        v90m_get_state(cl.m, &sc); v90m_get_state(an.m, &sa);
        printf("  V.22bis, a steady %d/%d Hz tone in data mode: answerer end %d after %d ms, caller end %d after %d ms\n",
               1200 + 5 * run, 2400 + 5 * run, (int)sa.end, t_a < 0 ? -1 : (t_a - t_tone) / 8, (int)sc.end, t_c < 0 ? -1 : (t_c - t_tone) / 8);
        CHECK_EQ_I(sa.end, V90M_END_LOST); CHECK(t_a >= 0 && t_a - t_tone <= 8000 * 30);
        CHECK_EQ_I(sc.end, V90M_END_LOST); CHECK(t_c >= 0 && t_c - t_tone <= 8000 * 30);
        v90m_destroy(cl.m); v90m_destroy(an.m); v90m_async_destroy(cl.a); v90m_async_destroy(an.a);
    }
}

/* MNP in the endpoint's configuration: the defaults, each range's edges
 * (accepted) and one past them (V90M_EINVAL), the rule that N401 256
 * needs parameter 8 bit 1, and the endpoint's memory, pinned */
static void test_ec_mnp_cfg(void)
{
    static union { v90m_align a; uint8_t b[V90M_EC_MEM_SIZE]; } mem;
    v90m_ec_cfg c, b;
    v90m_ec_t *e;
    int err, k;
    v90m_ec_cfg_default(&c, 0);
    CHECK_EQ_I(c.mnp.enable, 0); CHECK_EQ_I(c.mnp.k, 8); CHECK_EQ_I(c.mnp.n401, 64);
    CHECK_EQ_I(c.mnp.opt, 2); CHECK_EQ_I(c.mnp.framing, 3); CHECK_EQ_I(c.mnp.t401_min_ms, 1500);
    CHECK_EQ_I(c.mnp.n400, 12);
    v90m_ec_cfg_default(&b, 1);
    CHECK(memcmp(&b.mnp, &c.mnp, sizeof c.mnp) == 0);
    e = v90m_ec_init(mem.b, sizeof mem.b, &c, &err);
    CHECK(e != NULL);
    if (!e) return;
    for (k = 0; k < 14; k++) {
        int *f, lo, hi;
        b = c;
        switch (k / 2) {
        case 0: f = &b.mnp.enable; lo = 0; hi = 1; break;
        case 1: f = &b.mnp.k; lo = 1; hi = 8; break;
        case 2: f = &b.mnp.n401; lo = 1; hi = 256; b.mnp.opt = 3; break;
        case 3: f = &b.mnp.opt; lo = 0; hi = 3; break;
        case 4: f = &b.mnp.framing; lo = 2; hi = 3; break;
        case 5: f = &b.mnp.t401_min_ms; lo = 500; hi = 60000; break;
        default: f = &b.mnp.n400; lo = 1; hi = 255; break;
        }
        *f = k % 2 ? hi : lo;
        if (v90m_ec_reset(e, &b) != V90M_OK) printf("  MNP field %d: edge %d refused\n", k / 2, *f);
        CHECK_EQ_I(v90m_ec_reset(e, &b), V90M_OK);
        *f = k % 2 ? hi + 1 : lo - 1;
        CHECK_EQ_I(v90m_ec_reset(e, &b), V90M_EINVAL);
        err = 99; CHECK(v90m_ec_create(&b, &err) == NULL); CHECK_EQ_I(err, V90M_EINVAL);
    }
    b = c; b.mnp.n401 = 256; b.mnp.opt = 2;
    CHECK_EQ_I(v90m_ec_reset(e, &b), V90M_EINVAL);
    b.mnp.opt = 0; CHECK_EQ_I(v90m_ec_reset(e, &b), V90M_EINVAL);
    b.mnp.opt = 1; CHECK_EQ_I(v90m_ec_reset(e, &b), V90M_OK);
    b.mnp.opt = 3; CHECK_EQ_I(v90m_ec_reset(e, &b), V90M_OK);
    b.mnp.n401 = 255; b.mnp.opt = 2; CHECK_EQ_I(v90m_ec_reset(e, &b), V90M_OK);
    /* the line rates (MNP's T401): each > 0, NULL refused; LAPM keeps its own */
    CHECK_EQ_I(v90m_ec_set_rates(e, 14400, 14400), V90M_OK);
    CHECK_EQ_I(v90m_ec_set_rates(e, 300, 1200), V90M_OK);
    CHECK_EQ_I(v90m_ec_set_rates(e, 0, 1200), V90M_EINVAL);
    CHECK_EQ_I(v90m_ec_set_rates(e, 2400, -1), V90M_EINVAL);
    CHECK_EQ_I(v90m_ec_set_rates(NULL, 2400, 2400), V90M_EINVAL);
    {
        /* pinned as v90m_mem_size is (x86-64 and 32-bit ARM; elsewhere the
         * check holds by construction, so every target counts the same) */
#if defined(__x86_64__)
        size_t expect = 54640;
#elif defined(__arm__)
        /* 0.8.0 (F15), V.44's 8192 history: ARMv5, ARMv7 and CI's armv7hf */
        size_t expect = 54396;
#else
        size_t expect = v90m_ec_mem_size();
#endif
        CHECK_EQ_I(v90m_ec_mem_size(), expect);
        CHECK(v90m_ec_mem_size() <= V90M_EC_MEM_SIZE);
    }
}

/* ---- v90m_ec_link_hst: the endpoint tied to an answering modem for HST ---- */
static void test_ec_link_hst(void)
{
    static union { v90m_align a; uint8_t b[V90M_EC_MEM_SIZE]; } ecmem;
    v90m_cfg c; v90m_ec_cfg ec; v90m_t *m, *o; v90m_ec_t *e, *eo; int err, i;
    int16_t rx[800], tx[800];

    v90m_cfg_default(&c); c.modulations |= V90M_MOD_HST;
    m = v90m_create(&c, &err);
    CHECK(m != NULL);
    v90m_cfg_default(&c); c.role = V90M_ROLE_ORIGINATE;
    o = v90m_create(&c, &err);
    CHECK(o != NULL);
    v90m_ec_cfg_default(&ec, 0);
    e = v90m_ec_init(ecmem.b, sizeof ecmem.b, &ec, &err);       /* MNP off (the default) */
    CHECK(e != NULL);
    if (!m || !o || !e) return;
    CHECK_EQ_I(v90m_ec_link_hst(NULL, m), V90M_EINVAL);
    CHECK_EQ_I(v90m_ec_link_hst(e, NULL), V90M_EINVAL);
    CHECK_EQ_I(v90m_ec_link_hst(e, m), V90M_EINVAL);           /* mnp.enable 0 */
    ec.mnp.enable = 1;
    CHECK_EQ_I(v90m_ec_reset(e, &ec), V90M_OK);
    CHECK_EQ_I(v90m_ec_link_hst(e, o), V90M_EINVAL);           /* a calling modem */
    CHECK_EQ_I(v90m_ec_link_hst(e, m), V90M_OK);
    CHECK_EQ_I(v90m_ec_link_hst(e, m), V90M_OK);               /* again: still undecided */
    v90m_ec_cfg_default(&ec, 1); ec.mnp.enable = 1;             /* an originator has no MNP */
    eo = v90m_ec_create(&ec, &err);
    CHECK(eo != NULL);
    CHECK_EQ_I(v90m_ec_link_hst(eo, m), V90M_EINVAL);
    v90m_ec_destroy(eo);
    /* a reset with MNP off unlinks; with it on, link again */
    v90m_ec_cfg_default(&ec, 0);
    CHECK_EQ_I(v90m_ec_reset(e, &ec), V90M_OK);
    CHECK_EQ_I(v90m_ec_link_hst(e, m), V90M_EINVAL);
    ec.mnp.enable = 1;
    CHECK_EQ_I(v90m_ec_reset(e, &ec), V90M_OK);
    CHECK_EQ_I(v90m_ec_link_hst(e, m), V90M_OK);
    /* silence past ANSam: the modem has decided (the legacy answer
     * sequence): too late to link */
    memset(rx, 0, sizeof rx);
    for (i = 0, err = V90M_OK; i < 80 && err == V90M_OK; i++) err = v90m_process_linear(m, rx, tx, 800);
    CHECK_EQ_I(err, V90M_OK);
    CHECK_EQ_I(v90m_ec_link_hst(e, m), V90M_ESTATE);
    /* v90m_reset starts a new call: undecided again, linked again */
    v90m_cfg_default(&c); c.modulations |= V90M_MOD_HST;
    CHECK_EQ_I(v90m_reset(m, &c), V90M_OK);
    CHECK_EQ_I(v90m_ec_link_hst(e, m), V90M_OK);
    v90m_ec_destroy(e);
    v90m_destroy(m);
    v90m_destroy(o);
}


/* ---- V90M_OPT_HST_XID and v90m_ec_get_hst_info (0.8.0) ---- */
static void test_opt_hst_xid(void)
{
    v90m_cfg c; v90m_t *m; v90m_ec_cfg ec; v90m_ec_t *e; v90m_hst_info i; int err;
    v90m_cfg_default(&c); c.modulations |= V90M_MOD_HST | V90M_OPT_HST_XID;
    m = v90m_create(&c, &err); CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK); v90m_destroy(m);
    /* without V90M_MOD_HST it changes nothing (test_answer_hst_xid's xid_no_mod_hst) */
    v90m_cfg_default(&c); c.modulations |= V90M_OPT_HST_XID;
    m = v90m_create(&c, &err); CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK); v90m_destroy(m);
    /* calling: ignored */
    v90m_cfg_default(&c); c.role = V90M_ROLE_ORIGINATE; c.modulations = V90M_MOD_V22 | V90M_MOD_V21 | V90M_OPT_HST_XID;
    m = v90m_create(&c, &err); CHECK(m != NULL); CHECK_EQ_I(err, V90M_OK); v90m_destroy(m);
    v90m_ec_cfg_default(&ec, 0); ec.mnp.enable = 1;
    e = v90m_ec_create(&ec, &err); CHECK(e != NULL);
    CHECK_EQ_I(v90m_ec_get_hst_info(NULL, &i), V90M_EINVAL);
    CHECK_EQ_I(v90m_ec_get_hst_info(e, NULL), V90M_EINVAL);
    memset(&i, 0x55, sizeof i);
    CHECK_EQ_I(v90m_ec_get_hst_info(e, &i), V90M_OK);
    CHECK_EQ_I(i.via, V90M_HST_VIA_NONE);
    CHECK_EQ_I(i.their_flags, -1); CHECK_EQ_I(i.their_rates, -1); CHECK_EQ_I(i.their_f1, -1);
    CHECK_EQ_I(i.our_flags, -1); CHECK_EQ_I(i.our_rates, -1); CHECK_EQ_I(i.our_f1, -1);
    CHECK_EQ_I(i.trigger, V90M_HST_BY_NONE);
    v90m_ec_destroy(e);
    printf("opt_hst_xid: answering with and without V90M_MOD_HST, calling (ignored): OK; a fresh endpoint's "
           "HST info: via %d, values -1, trigger %d\n", i.via, i.trigger);
}

int main(void)
{
    test_cfg();
    test_errors();
    test_g711();
    test_call();
    test_blocks();
    test_ec();
    test_ec_abort();
    test_originate();
    test_v22_s1_tone();
    test_bell();
    test_bell_originate();
    test_x2();
    test_k56();
    test_k56_reneg();
    test_k56_retrain();
    test_k56_versions();
    test_v34_cap();
    test_end_codes();
    test_callbacks();
    test_destroy_calling();
    test_block_sizes();
    test_null();
    test_cfg_ranges();
    test_ec_mnp_cfg();
    test_ec_link_hst();
    test_opt_hst_xid();
    T_REPORT("api");
}
