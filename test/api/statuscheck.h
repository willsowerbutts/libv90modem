/* v90m_get_status against the separate getters (API-I1, owner D-F3; plan
 * F14's Review Focus 4): at a moment of a call, each member of
 * v90m_status, octet for octet, as its own getter fills it now. Every
 * struct starts from zero octets, as v90m_get_status's own does, so that
 * padding compares too. Test side only. */
#ifndef V90D_TEST_STATUSCHECK_H
#define V90D_TEST_STATUSCHECK_H
#include <stdio.h>
#include <string.h>
#include "v90modem.h"

static long sc_points, sc_bad;

/* 1 when every member is its getter's, else 0 (and the first one off is
 * printed, once) */
static int getters_same(const v90m_t *m, const char *where)
{
    v90m_status s;
    struct {
        v90m_state st; v90m_stats sx; v90m_diag d; v90m_v34_cap c; v90m_restarts r;
        v90m_k56 k; v90m_x2 x; v90m_qc q; v90m_data_end e; v90m_negotiation n; v90m_echo ec;
    } g;
    const char *off = NULL;
    memset(&s, 0xA5, sizeof s);
    memset(&g, 0, sizeof g);
    if (v90m_get_status(m, &s, sizeof s) != (int)sizeof s || s.size != sizeof s) off = "size";
    v90m_get_state(m, &g.st); v90m_get_stats(m, &g.sx); v90m_get_diag(m, &g.d);
    v90m_get_v34_cap(m, &g.c); v90m_get_restarts(m, &g.r); v90m_get_k56(m, &g.k);
    v90m_get_x2(m, &g.x); v90m_get_qc(m, &g.q); v90m_get_data_end(m, &g.e);
    v90m_get_negotiation(m, &g.n); (void)v90m_get_echo(m, &g.ec, sizeof g.ec);
#define SC_SAME(mem, gm) if (!off && memcmp(&s.mem, &g.gm, sizeof s.mem) != 0) off = #mem;
    SC_SAME(state, st) SC_SAME(stats, sx) SC_SAME(diag, d) SC_SAME(v34_cap, c) SC_SAME(restarts, r)
    SC_SAME(k56, k) SC_SAME(x2, x) SC_SAME(qc, q) SC_SAME(data_end, e) SC_SAME(negotiation, n)
    SC_SAME(echo, ec)
#undef SC_SAME
    sc_points++;
    if (off) {
        if (!sc_bad) printf("  v90m_get_status: %s differs from its getter (%s)\n", off, where);
        sc_bad++;
        return 0;
    }
    return 1;
}

#endif
