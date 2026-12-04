/* v90m-replay: play a recorded call into the answering modem and report what
 * it made of it, phase by phase. The tool to run on a recording that comes
 * with a bug report (README: "Reporting a bug").
 *
 *   v90m-replay [-a] [-V] [-3] [-9] [-Q] [-x [-A]] [-k | -K] [-1] [-R] [-L] [-W] [-B] [-H] [-M] [-F] [-X] [-u BPS] [-d BPS] [-l DBM0 | -r RMS] [-e SAMPLES] [-P CODE] [-s SAMPLE] [-b FILE] RECORDING
 *
 *   -a          A-law line (mu-law otherwise)
 *   -V          V.90 not offered (V.34 and below)
 *   -3          V.34 without 3429 symbols a second (V90M_OPT_V34_NO_3429, 0.8.0
 *               F19): the INFO0a and the choice of 0.7.x
 *   -9          V.92 offered (PCM upstream up to 48000 bit/s unless -u)
 *   -Q          with -9: a caller's V.92 QC1a is not taken
 *               (V90M_OPT_NO_QC): V.8 as 0.7.3 and earlier answered. The
 *               replay proof's V.92 sets: their recordings were answered
 *               so, and an open-loop replay that took the QC1a of a V.92
 *               caller (a U.S. Robotics 5686 sends one) would part from
 *               them at its QCA1d. Without -Q, a QC1a heard adds a line to
 *               the report: "qc: heard 1 uqts U lapm P accepted A level L
 *               toneq T fallback F short S" (v90m_get_qc), after the
 *               modulation line; without -9, or with -Q, there is none
 *   -x          x2 offered; when the client's marker came, a line "x2: marker M,
 *               retrains F + O, index I, up U" (v90m_get_x2) after the
 *               modulation line
 *   -A          with -x and -a: A-law x2 offered (V90M_OPT_X2_ALAW)
 *   -k          K56flex offered: V.8bis comes first, and what the recording
 *               holds is lined up with our answer tone after it (V.8bis
 *               then hears silence and gives up)
 *   -K          K56flex offered as 0.7.1 offered it (-k with
 *               V90M_OPT_K56_V2_ONLY): our CL offers version 2 alone (0x42)
 *               and every selection is acknowledged. The replay proof's
 *               K56flex sets: their recordings were answered so, and an
 *               open-loop replay with 0.7.2's CL (0x43) would part from them
 *               at the CL
 *   -1          with -k: a client's selection of K56flex version 1 is
 *               acknowledged (V90M_OPT_K56_V1, experimental), as a host's
 *               test number may be set up
 *   -L          with -k on an A-law recording (-a): K56flex offered there
 *               (V90M_OPT_K56_ALAW, experimental, 0.8.0)
 *   -R          with -k: K56flex's real-server training profile
 *               (V90M_OPT_K56_REAL, experimental, 0.8.0)
 *   -B          Bell 103 and Bell 212A offered too (V90M_MOD_BELL103,
 *               V90M_MOD_BELL212A), as a host may offer them (nsdiald's
 *               sidecar lists them as bell103, bell212): without them a
 *               caller without V.8 hears no 2225 Hz from us after 4 s
 *   -H          HST offered (V90M_MOD_HST) and the V.42 endpoint linked
 *               to the modem for it (MNP on, v90m_ec_link_hst before the
 *               first sample; the rates given at CONNECTED and each
 *               change; DATA_STOPPED / DATA_MOVING passed on), as a host
 *               offering HST does. A caller that sent neither CM nor AA
 *               then meets the HST wait, and the report ends with an "HST"
 *               section: the wait and what the detector heard, the
 *               training segments we sent, the back receivers' locks, the
 *               rates (ours, the far end's, the ones MNP agreed), the
 *               reversals and how the call ended. A caller that sent CM or
 *               AA gets exactly the report it gets without -H
 *   -X          with -H: HST through the V.42 XID offered too
 *               (V90M_OPT_HST_XID): a V.22bis caller at 2400 whose LAPM XID
 *               carries the USR "HST" set gets ours, and its DM switches
 *               the call to HST. A caller whose XID has no such set gets
 *               exactly the report it gets with -H alone (the replay
 *               proof's hstx set). With -F, an "hst-xid" report follows,
 *               each line with its time (ms from the file's start): our
 *               XID response's octets, the commit and its trigger, our
 *               last V.22bis sample, our first AB symbol and each change
 *               of our forward segment with its symbols, the back lane's
 *               first lock, every MNP frame taken (type, N(R) or N(SA),
 *               code) and every rate change carried out
 *   -M          in data mode transmit mark only (binary 1, the idle line)
 *               in place of what the V.42 endpoint sends: "our transmit
 *               differs in 0" then proves the recording modem sent nothing
 *               but mark
 *   -F          print the caller's V.42 frames: the HDLC frames in the bits
 *               the V.42 endpoint receives, one line each with the time,
 *               length, address, control and frame type (SABME, UA, I with
 *               N(S) / N(R), RR, XID, ...), and whether its FCS (16 or
 *               32 bits) held; a count of them at the end
 *   -u, -d BPS  upstream / downstream rate ceilings (33600 or 48000; 56000)
 *   -l DBM0     transmit level (default -12); a decimal such as -14.4 is
 *               accepted, to 0.01 dB (the library's level is an rms value,
 *               so any step is possible; whole numbers give the same level
 *               as ever)
 *   -r RMS      transmit level as the rms itself, 1..16384: the level a
 *               recording's sidecar gives (nsdiald's tx_level_rms), which no
 *               -l may reach exactly. Of -l and -r the last one given holds
 *   -W          the host was linear both ways (v90m_process_linear, as
 *               audiosocket-modem is behind Asterisk's AudioSocket), the line
 *               G.711 beyond it: a linear receive recording only; its sent
 *               codewords are what reached the line
 *   -e SAMPLES  the echo delay, as the recording modem was told (default: measured)
 *   -P CODE     INFO0d maximum power code, 1..31 (default 23)
 *   -s SAMPLE   start the modem at this sample of the recording (0-based),
 *               with no search for the answer tone and no silence assumed
 *               before it, for a recording that begins at the answer tone.
 *               Times in the report are the recording's, as without -s.
 *               With -k, the alignment
 *               after V.8bis is not made: the modem starts cold at SAMPLE.
 * The modem must be set up as the recording modem was: what it hears holds
 * the echo of what that modem sent. "our transmit differs from the
 * recording in 0" at the end says it was.
 *
 * RECORDING: per 10 ms block 80 codewords heard then 80 sent; or the octets
 * "V90DLIN1" and then per block 80 little-endian 16-bit linear samples heard
 * and 80 codewords sent (a codec with linear receive).
 *
 * Built from the sources with the modem's trace hooks in (-DP34D_TRACE);
 * the lines it prints come from tools/trace.c, shared with v90d's server
 * replay. V92_TRACE=FILE in the environment: a line per sample of the V.92
 * engine. bits.txt: the bits the V.90 / V.34 receiver decided. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include "v90modem_priv.h"
#include "v90_pcm.h"
#include "trace.h"
#include "rec.h"

/* the transmit level in hundredths of dBm0 (at most 0) as the library's rms
 * value: whole dB by the steps this tool always used, the rest by steps of
 * 0.01 dB (0.99884937 in Q30, from 10^(-0.01/20)), the value held to 16
 * fractional bits meanwhile */
static int level_rms(int hund)
{
    int32_t v = 15770;
    int dbm0, f;
    if (hund > 0) hund = 0;
    dbm0 = hund / 100;                          /* 0 or negative */
    f = hund % 100;
    for (; dbm0 < 0; dbm0++) v = (v * 29205 + 16384) >> 15;
    if (f < 0) {
        int64_t w = (int64_t)v * 65536;
        for (; f < 0; f++) w = (w * 1072506344 + ((int64_t)1 << 29)) >> 30;
        v = (int32_t)((w + 32768) >> 16);
    }
    return (int)v;
}

/* [+-]digits[.d[d]] -> hundredths, without strtod or atof (locale); the
 * integer part up to 3 digits */
static int parse_level(const char *s, int *hund)
{
    int neg = 0, ip = 0, n = 0, fp = 0, fd = 0;
    if (*s == '-' || *s == '+') neg = *s++ == '-';
    for (; *s >= '0' && *s <= '9'; s++, n++) ip = ip * 10 + (*s - '0');
    if (n == 0 || n > 3) return -1;
    if (*s == '.') {
        for (s++; *s >= '0' && *s <= '9'; s++, fd++) fp = fp * 10 + (*s - '0');
        if (fd == 0 || fd > 2) return -1;
        if (fd == 1) fp *= 10;
    }
    if (*s) return -1;
    *hund = (ip * 100 + fp) * (neg ? -1 : 1);
    return 0;
}

/* a plain count: digits only, at most 9 */
static int parse_count(const char *s, long *v)
{
    int n = 0;
    long x = 0;
    for (; *s >= '0' && *s <= '9'; s++, n++) x = x * 10 + (*s - '0');
    if (n == 0 || n > 9 || *s) return -1;
    *v = x;
    return 0;
}

/* -X with -F: the hst-xid report (xid_watch, below) */
static void xid_frame(const uint8_t *f, int len);
static void xid_our_bit(int b);

/* the data side: V.42, answering, from the moment the modem connects */
static v90m_ec_t *ec;
static int ec_on;
static long bits_rx, bits_tx;
static int opt_mark;     /* -M: mark only in data mode */
static int get(void *u)
{
    int b;
    (void)u; bits_tx++;
    b = ec_on && !opt_mark ? v90m_ec_tx_bit(ec) : 1;
    xid_our_bit(b);
    return b;
}
static FILE *rxbits;     /* RXBITS=FILE in the environment: every bit received in data mode */

/* -F: the caller's V.42 frames, from the bits put() is given */
static int opt_frames;
static long now;         /* the sample being replayed, for the frame lines */
static v42hdlc_rx_t fr_rx;
static unsigned long fr_good, fr_bad;

/* the frame type from its control field (V.42 8.2, modulo 128) */
static void frame_type(const uint8_t *f, int len, char *out, size_t n)
{
    static const struct { uint8_t c; const char *name; } un[] = {
        { 0x6F, "SABME" }, { 0x63, "UA" }, { 0x0F, "DM" }, { 0x43, "DISC" },
        { 0x87, "FRMR" }, { 0xAF, "XID" }, { 0xE3, "TEST" }, { 0x03, "UI" } };
    static const char *sn[4] = { "RR", "RNR", "REJ", "SREJ" };
    uint8_t c = f[1];
    size_t k;
    if (!(c & 1)) {
        if (len >= 3) snprintf(out, n, "I N(S) %d N(R) %d%s", c >> 1, f[2] >> 1, f[2] & 1 ? " P" : "");
        else snprintf(out, n, "I (short)");
    } else if ((c & 3) == 1) {
        if (len >= 3) snprintf(out, n, "%s N(R) %d%s", sn[(c >> 2) & 3], f[2] >> 1, f[2] & 1 ? " P/F" : "");
        else snprintf(out, n, "%s (short)", sn[(c >> 2) & 3]);
    } else {
        for (k = 0; k < sizeof un / sizeof un[0]; k++)
            if ((c & ~0x10) == un[k].c) { snprintf(out, n, "%s%s", un[k].name, c & 0x10 ? " P/F" : ""); return; }
        snprintf(out, n, "U 0x%02X", c);
    }
}

static void frame_bit(int b)
{
    char type[48];
    int len = v42hdlc_rx_bit(&fr_rx, b);
    if (len > 0) {
        fr_good++;
        xid_frame(fr_rx.buf, len);
        frame_type(fr_rx.buf, len, type, sizeof type);
        printf("%7.3f s    V.42 frame in: %d octets, address 0x%02X (C/R %d), control 0x%02X, %s, FCS-%d ok\n", now / 8000.0, len,
               fr_rx.buf[0], (fr_rx.buf[0] >> 1) & 1, fr_rx.buf[1], type, fr_rx.last_fcs32 ? 32 : 16);
    } else if (len == V42HDLC_RX_BAD_FCS) {
        /* the receiver keeps such a frame's octets in buf, not its length */
        fr_bad++;
        printf("%7.3f s    V.42 frame in: address 0x%02X, control 0x%02X, FCS bad\n", now / 8000.0, fr_rx.buf[0], fr_rx.buf[1]);
    }
}

static void put(void *u, int b)
{
    (void)u; bits_rx++;
    if (rxbits) fputc('0' + b, rxbits);
    if (opt_frames) frame_bit(b);
    if (ec_on) v90m_ec_rx_bit(ec, b);
}
static int rp_ones(void *u) { (void)u; return 1; }
static void rp_drop(void *u, int bit) { (void)u; (void)bit; }

/* TXBITS=FILE in the environment, with -x: the box's own downstream data
 * bits, decoded from the codewords it really sent (the replay's x2tx keeps
 * the frame grid; its map, before each frame, the levels) */
static FILE *txbits; static int txown;
static x2map_t tx_dec; static int tx_have, tx_k, tx_lev, tx_seg = -1; static uint8_t tx_oct[X2MAP_N]; static v90_scr_t tx_dscr;
static long tx_frames, tx_bad, tx_nbits;
static void x2_down(const x2tx_t *t, uint8_t sent)
{
    if (t->seg >= X2TX_SYNC && t->fpos == 1) {
        /* a frame begins: the decoder's own differential sign, from the
         * map's (re)starts: the first sync frame, and after a marker */
        if ((t->seg == X2TX_SYNC && tx_seg != X2TX_SYNC) || (tx_seg == X2TX_MARK && t->seg != X2TX_MARK))
            x2map_init(&tx_dec, 1, 0, 1);
        tx_seg = t->seg;
        tx_k = 0; tx_have = t->seg != X2TX_MARK;
        tx_dec.index = t->map.index; tx_dec.pad_mode = t->map.pad_mode; tx_dec.levels_a = t->map.levels_a;
        tx_lev = t->seg >= X2TX_START && t->seg <= X2TX_DATA && !t->map.levels_a;
    }
    if (tx_have && tx_k < X2MAP_N) {
        tx_oct[tx_k++] = sent;
        if (tx_k == X2MAP_N) {
            uint8_t in[X2MAP_N], bits[64]; int k, j, n;
            for (k = 0; k < X2MAP_N; k++) {
                const uint8_t *rv, *sn; int c = x2map_list(&tx_dec, k, &rv, &sn);
                in[k] = tx_oct[k];
                for (j = 0; j < c; j++) if ((sn[j] | 0x80) == (tx_oct[k] | 0x80)) { in[k] = (uint8_t)((rv[j] & 0x7f) | (tx_oct[k] & 0x80)); break; }
            }
            n = x2map_unframe(&tx_dec, in, bits);
            if (tx_lev) {
                tx_frames++;
                if (n < 0) { tx_bad++; n = x2map_bits(&tx_dec); for (k = 0; k < n; k++) bits[k] = 1; }
                for (k = 0; k < n; k++) fputc('0' + v90_descramble_gpc(&tx_dscr, bits[k]), txbits);
                tx_nbits += n;
            }
            tx_have = 0;
        }
    }
}

/* -H: the HST section of the report, gathered as the call goes (u.hst is
 * the answerer's union: what it holds is read while the phase is HST's).
 * Times are the recording's, in ms rounded from the sample count, printed
 * in integers */
#define HST_EV 96
static struct {
    int  on;                   /* ANS_HST_WAIT was entered */
    long wait_at, end_at;      /* the wait's start; the sample it ended (detected or not) */
    int  det;                  /* HST_DET_450 / _300, 0 nothing */
    int  after;                /* the phase the wait went to */
    int  seg, lock[2], tx, rx, agreed, la_rx;
    long conn_at;
    unsigned reversals;
    int  nev, lost;
    char ev[HST_EV][96];
} H;
static const char *seg_name(int s)
{
    static const char *n[] = { "off", "S1 (AB)", "S2 (CD)", "S3 (TRN)", "S4 (ones)", "data" };
    return s >= 0 && s <= HST_SEG_DATA ? n[s] : "?";
}
static void hst_ev(long i, const char *fmt, ...)
{
    va_list ap;
    int k;
    if (H.nev >= HST_EV) { H.lost++; return; }
    k = snprintf(H.ev[H.nev], sizeof H.ev[0], "%4ld.%03ld s  ", (i + 4) / 8 / 1000, (i + 4) / 8 % 1000);
    va_start(ap, fmt);
    vsnprintf(H.ev[H.nev] + k, sizeof H.ev[0] - (size_t)k, fmt, ap);
    va_end(ap);
    H.nev++;
}
static void hst_watch(const answer_t *a, const v90m_state *st, long i)
{
    if (!H.on) {
        if (a->phase != ANS_HST_WAIT) return;
        H.on = 1; H.wait_at = i; H.end_at = -1; H.conn_at = -1; H.seg = -1; H.lock[0] = H.lock[1] = -1;
    }
    if (H.end_at < 0 && a->phase != ANS_HST_WAIT) {
        H.end_at = i; H.after = (int)a->phase;
        if (a->phase == ANS_HST) H.det = a->u.hst.lane ? HST_DET_300 : HST_DET_450;
    }
    if (a->phase == ANS_HST) {
        const hst_t *h = &a->u.hst;
        int k, sg = hst_ftx_seg(&h->ftx);
        if (sg != H.seg) { H.seg = sg; hst_ev(i, "our forward transmitter: %s, code %d", seg_name(sg), (int)h->ftx.code); }
        for (k = 0; k < 2; k++) {
            int l = hst_brx_locked(&h->det.rx[k]);
            if (l != H.lock[k]) { H.lock[k] = l; hst_ev(i, "back receiver %d: %s", k ? 300 : 450, l ? "locked" : "not locked"); }
        }
        if (h->link.agreed && !H.agreed) {
            H.agreed = 1;
            hst_ev(i, "MNP agreed: rates 0x%02X, back channel %d", h->link.agreed_rates, h->link.back300 ? 300 : 450);
        }
        if (h->link.la_rx && !H.la_rx) { H.la_rx = 1; hst_ev(i, "the caller's confirming LA: MNP up"); }
        H.reversals = h->reversals;
    }
    if (st->connected && H.conn_at < 0) { H.conn_at = i; hst_ev(i, "connected: modulation %d, tx %d", (int)a->modulation, st->tx_bps); }
    if (st->connected && (st->tx_bps != H.tx || st->rx_bps != H.rx)) {
        H.tx = st->tx_bps; H.rx = st->rx_bps;
        hst_ev(i, "rates: %d bit/s sent, %d received", H.tx, H.rx);
    }
}
/* modem/answer.h's phases, each named */
static const char *const ph[] = { "V8", "V22", "V21", "FAILED", "P2", "P3", "V90", "RETRAIN", "V34", "V32", "V32_SIL", "P3X",
                                  "V92", "X2", "V8BIS", "K56", "K56RT", "HST_WAIT", "HST", "QC", "V23" };
typedef char ph_names_every_phase[sizeof ph / sizeof ph[0] == ANS_NPHASES ? 1 : -1];
static void hst_report(const v90m_state *st)
{
    int k;
    if (!H.on) return;
    printf("HST: the wait began at %ld.%03ld s", (H.wait_at + 4) / 8 / 1000, (H.wait_at + 4) / 8 % 1000);
    if (H.end_at < 0) printf(" and had not ended\n");
    else {
        printf("; after %ld ms, ", (H.end_at - H.wait_at) / 8);
        if (H.det) printf("the detector heard a back channel at %d bit/s\n", H.det == HST_DET_300 ? 300 : 450);
        else printf("no back channel detected: phase %s\n", H.after >= 0 && H.after < (int)(sizeof ph / sizeof ph[0]) ? ph[H.after] : "?");
    }
    for (k = 0; k < H.nev; k++) printf("HST: %s\n", H.ev[k]);
    if (H.lost) printf("HST: %d events more, not kept\n", H.lost);
    if (H.det) printf("HST: reversals %u; the end %d\n", H.reversals, (int)st->end);
}

static int opt_k56_real, opt_k56_alaw, opt_linhost;
static int opt_no3429, opt_alaw, opt_nov90, opt_v92, opt_noqc, opt_x2, opt_x2a, opt_k56, opt_k56_v2, opt_k56_v1, opt_bell, opt_hst, opt_hund = -1200, opt_up, opt_down = 56000, opt_echo = -1, opt_code;
/* -X with -F: the hst-xid report, gathered as the call goes (u.hst holds
 * the mailbox from the V.22bis connection on, the engine from the commit).
 * Times in ms from the file's start */
static int opt_xid;
#define XID_EV 160
static struct {
    int  on;                    /* the XID state was reported (V.22bis, the option) */
    int  committed, xs, seg, nsym, lock, code;
    int  resp_done;
    v42hdlc_rx_t our;           /* our transmitted bits, for our XID response */
    int  nev, lost;
    char ev[XID_EV][220];
} X;
static void xid_ev(long i, const char *fmt, ...)
{
    va_list ap;
    int k;
    if (X.nev >= XID_EV) { X.lost++; return; }
    k = snprintf(X.ev[X.nev], sizeof X.ev[0], "%6ld ms  ", (i + 4) / 8);
    va_start(ap, fmt);
    vsnprintf(X.ev[X.nev] + k, sizeof X.ev[0] - (size_t)k, fmt, ap);
    va_end(ap);
    X.nev++;
}
static void xid_our_bit(int b)
{
    int len;
    if (!(opt_xid && opt_frames && X.on && !X.resp_done)) return;
    len = v42hdlc_rx_bit(&X.our, b);
    if (len > 0 && X.our.buf[0] == 0x03 && (X.our.buf[1] & 0xEF) == 0xAF) {
        char hex[3 * 64 + 1];
        int k, n = 0;
        for (k = 0; k < len && k < 64; k++) n += snprintf(hex + n, sizeof hex - (size_t)n, " %02X", X.our.buf[k]);
        xid_ev(now, "our XID response, %d octets:%s", len, hex);
        X.resp_done = 1;
    }
}
static void xid_frame(const uint8_t *f, int len)
{
    if (!(opt_xid && X.committed)) return;
    switch (f[0]) {
    case 0x04: xid_ev(now, "MNP frame in: LT N(S) %d, %d octets", len > 1 ? f[1] : -1, len - 2); break;
    case 0x05: xid_ev(now, "MNP frame in: LA N(R) %d N(k) %d", len > 1 ? f[1] : -1, len > 2 ? f[2] : -1); break;
    case 0x06: xid_ev(now, "MNP frame in: LN N(SA) %d code 0x%02X", len > 1 ? f[1] : -1, len > 2 ? f[2] : 0); break;
    case 0x07: xid_ev(now, "MNP frame in: LNA N(RA) %d", len > 1 ? f[1] : -1); break;
    case 0x02: xid_ev(now, "MNP frame in: LD reason %d", len > 1 ? f[1] : -1); break;
    default:   xid_ev(now, "MNP frame in: type 0x%02X, %d octets", f[0], len); break;
    }
}
static void xid_watch(const answer_t *a, long i)
{
    static const char *seg[] = { "off", "AB", "CD", "TRN", "S4", "data", "A C C B" };
    const hst_t *h = &a->u.hst;
    if (!X.on) {
        int st;
        (void)answer_hst_link((answer_t *)a, &st);
        if (st != HST_LINK_XID) return;
        X.on = 1; X.xs = -1; X.seg = -1; X.code = 0;
        xid_ev(i, "the V.42 XID may start HST (V.22bis at 2400): the mailbox open");
    }
    if (!X.committed) {
        if (a->phase != ANS_HST || !h->xid) {
            if (h->link.xid_declined == 1 && X.committed == 0) { xid_ev(i, "declined: no HST on this call"); X.committed = -1; }
            return;
        }
        X.committed = 1;
        xid_ev(i, "commit, trigger %s", h->link.xid_by == HST_XID_BY_DM ? "the caller's DM" : "its carrier lost");
    }
    if (X.committed < 0 || a->phase != ANS_HST) return;
    if (h->xs != X.xs) {
        if (h->xs == HST_XS_GAP) xid_ev(i - 1, "our last V.22bis sample");
        X.xs = h->xs;
    }
    if (h->xs == HST_XS_WAIT || (h->xs == HST_XS_NONE && X.seg >= 0)) {
        int sg = hst_ftx_seg(&h->ftx);
        if (sg != X.seg) {
            if (X.seg >= 0) xid_ev(i, "  %s: %d symbols", seg[X.seg < 7 ? X.seg : 0], X.nsym);
            else xid_ev(i, "our first AB symbol");
            X.seg = sg; X.nsym = 0;
        }
        if (h->ftx.tx.newsym && sg != HST_SEG_DATA) X.nsym++;
    }
    if (!X.lock && X.seg >= 0 && hst_brx_locked(&h->det.rx[h->lane])) {
        X.lock = 1;
        xid_ev(i, "the back lane (%d bit/s) locked", h->lane ? 300 : 450);
    }
    if (h->xs == HST_XS_NONE && h->code != X.code) {
        if (X.code) xid_ev(i, "rate change carried out: code %d (%d bit/s)", (int)h->code, 2400 * (int)h->code);
        X.code = h->code;
    }
}
static void xid_report(void)
{
    int k;
    if (!X.on) return;
    for (k = 0; k < X.nev; k++) printf("hst-xid: %s\n", X.ev[k]);
    if (X.lost) printf("hst-xid: %d events more, not kept\n", X.lost);
}

static long opt_rms;    /* -r, 0 = from opt_hund */

static void configure(v90m_cfg *c, int lin)
{
    v90m_cfg_default(c);
    c->modulations = V90M_MOD_V21 | V90M_MOD_V22 | V90M_MOD_V32BIS | V90M_MOD_V34 | (opt_nov90 ? 0 : V90M_MOD_V90) | (opt_v92 ? V90M_MOD_V92 : 0)
                     | (opt_x2 ? V90M_MOD_X2 : 0) | (opt_k56 ? V90M_MOD_K56 : 0)
                     | (opt_bell ? V90M_MOD_BELL103 | V90M_MOD_BELL212A : 0) | (opt_hst ? V90M_MOD_HST : 0)
                     | (opt_k56_v2 ? V90M_OPT_K56_V2_ONLY : 0) | (opt_k56_v1 ? V90M_OPT_K56_V1 : 0)
                     | (opt_noqc ? V90M_OPT_NO_QC : 0) | (opt_x2a ? V90M_OPT_X2_ALAW : 0)
                     | (opt_k56_real ? V90M_OPT_K56_REAL : 0) | (opt_k56_alaw ? V90M_OPT_K56_ALAW : 0)
                     | (opt_hst && opt_xid ? V90M_OPT_HST_XID : 0) | (opt_no3429 ? V90M_OPT_V34_NO_3429 : 0);
    c->tx_level = opt_rms ? (int)opt_rms : level_rms(opt_hund);
    c->max_down_bps = opt_down;
    c->max_up_bps = opt_up ? opt_up : opt_v92 ? 48000 : 33600;
    c->alaw = opt_alaw;
    c->codec_linear_rx = lin && !opt_linhost;
    if (opt_linhost) c->alaw = 0;
    c->echo_delay = opt_echo;
    c->max_tx_code = opt_code;
    c->getbit = get;
    c->putbit = put;
}

/* a recording of up to 3 hours of 16-bit linear receive (100 blocks a
 * second of 240 octets, and the V90DLIN1 header); one longer is read to
 * this and said so (rec_read) */
#define REC_MAX (3L * 3600 * 100 * 240 + 8)

/* the file at path, in a buffer malloc'd to its size (REC_MAX at most);
 * its length, or -1 when it cannot be opened or there is no memory */
static long load_recording(const char *path, uint8_t **buf)
{
    FILE *f = fopen(path, "rb");
    long size;
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) || (size = ftell(f)) < 0) { fclose(f); return -1; }
    fclose(f);
    if (size > REC_MAX) size = REC_MAX;
    *buf = malloc((size_t)size + 1);
    if (!*buf) { fprintf(stderr, "v90m-replay: no memory for %ld octets\n", size); return -1; }
    return rec_read("v90m-replay", path, *buf, (size_t)size);
}

/* the link supervisor's decision records (0.9.0, stage 1): one line each */
static void db(char *b, size_t n, int v) { if (v == V90M_NA) snprintf(b, n, "-"); else snprintf(b, n, "%.1f", v / 10.0); }
static void print_decisions(v90m_t *m, long i)
{
    v90m_decision d;
    while (v90m_get_decision(m, &d, sizeof d) > 0) {
        char snr[16], avg[16], mg[16], st[16], bs[16], lv[16];
        db(snr, sizeof snr, d.snr_db10); db(avg, sizeof avg, d.avg_db10); db(mg, sizeof mg, d.margin_db10);
        db(st, sizeof st, d.step_db10); db(bs, sizeof bs, d.best_db10); db(lv, sizeof lv, d.level_db10);
        printf("%7.3f s    decision %u: %s, %s (%s); rx %d -> %d, tx %d; SNR %s mean %s margin %s fit %d step %s best %s level %s,"
               " below best %d s, hole %d ms ago; evidence %03x", i / 8000.0, (unsigned)d.seq, v90m_rule_name(d.rule),
               v90m_action_name(d.action), v90m_cause_name(d.cause), d.rx_bps, d.rx_bps_to, d.tx_bps, snr, avg, mg,
               d.fit_bps == V90M_NA ? -1 : d.fit_bps, st, bs, lv, d.below_best_s, d.since_hole_ms, d.evid);
        if (d.link.size) printf("; link I %u again %u REJ %u/%u bad %u T401 %u%s", d.link.i_sent, d.link.i_again,
                                d.link.rej_sent, d.link.rej_got, d.link.bad, d.link.t401, d.link.peer_busy ? " busy" : "");
        printf("\n");
    }
}

int main(int argc, char **argv)
{
    uint8_t *file = NULL;           /* the recording, malloc'd to its size (REC_MAX at most) */
    long *dsec = NULL, ndsec;       /* the differing samples of every second the recording holds */
    rec_t r; v90m_cfg c; v90m_ec_cfg ecc; v90m_t *m; answer_t *a;
    long len, ans, k0, i, diff = 0, first = -1;
    int arg, err, lv = -1, lr = -1;
    long start = -1;
    int bad = 0;
    const char *bits_path = "bits.txt";

    for (arg = 1; arg < argc && argv[arg][0] == '-' && argv[arg][1]; arg++) {
        const char *o = argv[arg];
        if (!strcmp(o, "-a")) opt_alaw = 1;
        else if (!strcmp(o, "-V")) opt_nov90 = 1;
        else if (!strcmp(o, "-9")) opt_v92 = 1;
        else if (!strcmp(o, "-Q")) opt_noqc = 1;
        else if (!strcmp(o, "-3")) opt_no3429 = 1;
        else if (!strcmp(o, "-A")) opt_x2a = 1;
        else if (!strcmp(o, "-x")) opt_x2 = 1;
        else if (!strcmp(o, "-k")) opt_k56 = 1;
        else if (!strcmp(o, "-K")) opt_k56 = opt_k56_v2 = 1;
        else if (!strcmp(o, "-1")) opt_k56_v1 = 1;
        else if (!strcmp(o, "-R")) opt_k56_real = 1;
        else if (!strcmp(o, "-L")) opt_k56_alaw = 1;
        else if (!strcmp(o, "-B")) opt_bell = 1;
        else if (!strcmp(o, "-H")) opt_hst = 1;
        else if (!strcmp(o, "-X")) opt_xid = 1;
        else if (!strcmp(o, "-W")) opt_linhost = 1;
        else if (!strcmp(o, "-M")) opt_mark = 1;
        else if (!strcmp(o, "-F")) opt_frames = 1;
        else if (arg + 1 < argc && !strcmp(o, "-b")) bits_path = argv[++arg];
        else if (arg + 1 < argc && !strcmp(o, "-u")) opt_up = atoi(argv[++arg]);
        else if (arg + 1 < argc && !strcmp(o, "-d")) opt_down = atoi(argv[++arg]);
        else if (arg + 1 < argc && !strcmp(o, "-l")) { if (parse_level(argv[++arg], &opt_hund)) bad = 1; opt_rms = 0; }
        else if (arg + 1 < argc && !strcmp(o, "-r")) {
            if (parse_count(argv[++arg], &opt_rms) || opt_rms < 1 || opt_rms > V90M_TX_LEVEL_MAX) bad = 1;
        }
        else if (arg + 1 < argc && !strcmp(o, "-s")) { if (parse_count(argv[++arg], &start)) bad = 1; }
        else if (arg + 1 < argc && !strcmp(o, "-e")) opt_echo = atoi(argv[++arg]);
        else if (arg + 1 < argc && !strcmp(o, "-P")) opt_code = atoi(argv[++arg]);
        else break;
    }
    if (bad || arg >= argc || (len = load_recording(argv[arg], &file)) < 0) {
        fprintf(stderr, "usage: v90m-replay [-a] [-V] [-3] [-9] [-Q] [-x [-A]] [-k | -K] [-1] [-R] [-L] [-W] [-B] [-H] [-M] [-F] [-X] [-u BPS] [-d BPS] [-l DBM0 | -r RMS] [-e SAMPLES] [-P CODE] [-s SAMPLE] [-b FILE] RECORDING\n"
                        "  -l: a number with up to two decimals, e.g. -14.4; -r: the transmit rms, 1..16384;\n"
                        "  -s: a sample index, 0 or more; -B: Bell 103 and 212A offered too;\n"
                        "  -K: K56flex as 0.7.1 offered it (version 2 alone); -1: K56flex version 1 accepted;\n"
                        "  -R: K56flex's real-server training profile; -L: K56flex on an A-law line;\n"
                        "  -H: HST offered, the V.42 endpoint linked (MNP on); -X: with -H, HST through the V.42 XID too;\n"
                        "  -W: the host linear both ways (v90m_process_linear), a linear recording only;\n"
                        "  -M: mark only in data mode; -F: print the caller's V.42 frames\n");
        return 2;
    }
    rec_open(&r, file, len);
    ndsec = r.n / 8000 + 2;
    dsec = calloc((size_t)ndsec, sizeof *dsec);
    if (!dsec) { fprintf(stderr, "v90m-replay: no memory\n"); return 1; }
    if (opt_linhost && !r.lin) { fprintf(stderr, "-W: the recording's receive is not linear\n"); return 2; }
    printf("recording: %s receive, %ld samples\n", r.lin ? "16-bit linear" : "companded", r.n);
    trace_bits_path = bits_path;
    if (getenv("RXBITS")) rxbits = fopen(getenv("RXBITS"), "w");
    if (getenv("TXBITS")) txbits = fopen(getenv("TXBITS"), "w");
    txown = getenv("TXOWN") != NULL;            /* TXBITS from our own transmit (checks the decoder) */
    v90_scr_init(&tx_dscr);
    v42hdlc_rx_init(&fr_rx);
    v42hdlc_rx_set_fcs(&fr_rx, V42HDLC_FCS_EITHER);
    v42hdlc_rx_init(&X.our);

    configure(&c, r.lin);
    if (!(m = v90m_create(&c, &err))) { fprintf(stderr, "v90m_create: %d\n", err); return 1; }
    a = v90m__answer(m);
    if (start >= 0) {
        if (start >= r.n) { fprintf(stderr, "-s %ld: the recording has %ld samples\n", start, r.n); return 2; }
        k0 = 0; ans = start;
        printf("the modem starts at sample %ld of the recording (%.3f s); times are the recording's\n", start, start / 8000.0);
    } else {
    /* where this modem starts its answer tone: run it on silence until it
     * sends its first sound, which is what rec_answer() finds (with
     * K56flex offered: the first after V.8bis, which hears nothing) */
    for (k0 = 0; k0 < 8000 * 5; k0++) {
        uint8_t s = opt_alaw ? 0xD5 : 0xFF, t;
        v90m_process_g711(m, &s, &t, 1);
        if (!rec_silent(opt_alaw, t) && a->phase != ANS_V8BIS) break;
    }
    ans = rec_answer(&r, opt_alaw);
    if (ans < 0) { fprintf(stderr, "no answer tone in the recording\n"); return 1; }
    printf("answer tone at %.3f s in the recording; the modem starts %.3f s before it\n", ans / 8000.0, k0 / 8000.0);
    }

    v90m_ec_cfg_default(&ecc, 0);
    if (opt_hst) ecc.mnp.enable = 1;
    ec = v90m_ec_create(&ecc, &err);
    v90m_reset(m, &c);
    if (opt_hst && (err = v90m_ec_link_hst(ec, m)) != V90M_OK) { fprintf(stderr, "v90m_ec_link_hst: %d\n", err); return 1; }
    trace_reset();
    tr_on = 1;
    for (i = start >= 0 ? start : ans - k0; i < r.n; i++) {
        uint8_t want = 0xFF, tx; v90m_state st;
        now = i;
        if (i < 0) { uint8_t s = opt_alaw ? 0xD5 : 0xFF; v90m_process_g711(m, &s, &tx, 1); continue; }
        want = rec_sent(&r, i);
        /* the echo cancellers take what was really sent as their reference
         * once data moves (V.34, V.92): this modem's data are not the
         * recording's */
        rec_tx = (int16_t)v90_octet_linear(opt_alaw, want);
        rec_tx_on = (a->phase == ANS_V34 && a->connected)
                    || (a->phase == ANS_X2 && (a->u.x2.state == X2D_START || a->u.x2.state == X2D_DATA || a->u.x2.state == X2D_RENEG));
        if (rec_tx92 && (a->phase == ANS_V92 || a->phase == ANS_P3X)) { a->u.v92.cfg.getbit = rp_ones; a->u.v92.cfg.putbit = rp_drop; }
        if (opt_linhost) { int16_t x = rec_heard_lin(&r, i), y; v90m_process_linear(m, &x, &y, 1); tx = v90m_g711_encode(0, y); }
        else if (r.lin) { int16_t x = rec_heard_lin(&r, i); v90m_process_lin_rx(m, &x, &tx, 1); }
        else { uint8_t x = rec_heard_octet(&r, i); v90m_process_g711(m, &x, &tx, 1); }
        if (tx != want) { if (first < 0) first = i; diff++; dsec[i / 8000]++; }
        if (txbits && a->phase == ANS_X2) x2_down(&a->u.x2.tx, txown ? tx : want);

        trace_a(a, i);
        v90m_get_state(m, &st);
        if (st.connected && !ec_on) {
            v90m_ec_reset(ec, &ecc);
            ec_on = 1;
        }
        if (opt_hst) {
            /* the host pattern for HST (docs/error-control.md): the rates
             * after the reset and at each change, the line's stops */
            static int ltx, lrx, lmv, stopped;
            if (ec_on && (st.tx_bps != ltx || st.rx_bps != lrx) && st.tx_bps > 0 && st.rx_bps > 0) {
                ltx = st.tx_bps; lrx = st.rx_bps;
                v90m_ec_set_rates(ec, ltx, lrx);
            }
            if (ec_on && st.moving != lmv) {
                if (lmv) { v90m_ec_line_stopped(ec); stopped = 1; }
                else if (stopped) { v90m_ec_line_restored(ec); stopped = 0; }
                lmv = st.moving;
            }
            hst_watch(a, &st, i);
            if (opt_xid && opt_frames) xid_watch(a, i);
        }
        if (ec_on && i % 8 == 0) v90m_ec_tick(ec, 1);
        if (ec_on && i % 80 == 0) {
            /* (the host's part: its V.42 counters, for the decision records) */
            v90m_ec_status es; v90m_link_counts lc;
            v90m_ec_get_status(ec, &es);
            memset(&lc, 0, sizeof lc);
            lc.size = sizeof lc; lc.peer_busy = es.peer_busy;
            lc.i_sent = (unsigned)es.tx_i; lc.i_again = (unsigned)es.tx_i_retx;
            lc.rej_sent = (unsigned)es.tx_rej; lc.rej_got = (unsigned)es.rx_rej;
            lc.bad = (unsigned)es.rx_frames_bad; lc.t401 = (unsigned)es.t401_expiries;
            v90m_link_report(m, &lc);
        }
        print_decisions(m, i);
        {
            int s = ec_on ? v90m_ec_state(ec) : -1;
            if (s != lv || a->retrains != lr) {
                lv = s; lr = a->retrains;
                printf("%7.3f s    V.42 state %d, retrains %d, p34 state %d\n", i / 8000.0, lv, lr, (int)a->p34.state);
            }
            if (ec_on && a->phase == ANS_X2 && i % 8000 == 0) {
                v90m_ec_status es; v90m_ec_get_status(ec, &es);
                printf("%7.3f s      x2 data: state %d, index %d pad %d, %d down %d up, receiver mse %.1f dB, LAPM rx %lu bad %lu, rx I %lu, bits %ld down %ld, timing %+.0f ppm\n", i / 8000.0,
                       (int)a->u.x2.state, a->u.x2.index, a->u.x2.pad_mode, a->u.x2.down_rate, a->u.x2.up_rate,
                       10 * log10(a->u.x2.up.rx.mse / 65536.0 + 1e-9), es.rx_frames, es.rx_frames_bad, es.rx_i, bits_rx, tx_nbits,
                       (double)a->u.x2.up.rx.t_integ / (1 << 24) / (8000.0 / a->u.x2.sym_rate) * 1e6);
            }
            if (ec_on && a->phase == ANS_V90 && i % 16000 == 0) {
                v90m_ec_status es; v90m_ec_get_status(ec, &es);
                printf("%7.3f s      data: receiver mse %.1f dB, LAPM rx bad %lu, rx I %lu, tx I %lu, p34 state %d\n", i / 8000.0,
                       10 * log10(a->p34.up.rx.mse / 65536.0 + 1e-9), es.rx_frames_bad, es.rx_i, es.tx_i, (int)a->p34.state);
            }
        }
        {
            static int lm = -1, lrt = -1, lc = -1;
            if (st.moving != lm || st.retraining != lrt || st.connected != lc) {
                printf("%7.3f s    modem connected %d moving %d retraining %d\n", i / 8000.0, st.connected, st.moving, st.retraining);
                lm = st.moving; lrt = st.retraining; lc = st.connected;
            }
        }
        trace_b(a, i);
        if (st.end != V90M_END_NONE) { printf("%7.3f s  the modem stopped (%d)\n", i / 8000.0, (int)st.end); break; }
    }
    {
        v90m_stats sx; v90m_get_stats(m, &sx);
        printf("modulation %d, %d bit/s down, %d up, SNR %.1f dB, round trip %d, echo delay %d, %u retrains, %u renegotiations; %ld bits received\n",
               (int)sx.modulation, sx.tx_bps, sx.rx_bps, sx.snr_db10 / 10.0, sx.rtd, sx.echo_delay, sx.retrains, sx.renegotiations, bits_rx);
    }
    if (opt_v92 && !opt_noqc) {
        /* only where QC could be taken: the reports of -Q and of runs
         * without -9 stay as 0.7.3's (the replay proof) */
        v90m_qc q; v90m_get_qc(m, &q);
        if (q.heard)
            printf("qc: heard %d uqts %d lapm %d accepted %d level %d toneq %d fallback %d short %d\n",
                   q.heard, q.uqts, q.lapm, q.accepted, q.level_db10, q.toneq_ms, q.fallback, q.short_p2);
    }
    {
        /* an x2 client's marker came (0.8.0): what x2 made of it; a run
         * whose client sent none prints nothing, as before */
        v90m_x2 x; v90m_get_x2(m, &x);
        if (x.marker >= 0)
            printf("x2: marker %02x, retrains %d + %d, index %d, up %d\n", (unsigned)x.marker, x.retrains_far, x.retrains_ours,
                   x.asked_index, x.up_bps);
    }
    if (opt_hst) { v90m_state st; v90m_get_state(m, &st); hst_report(&st); }
    if (opt_xid && opt_frames) xid_report();
    for (i = 0; i < ndsec; i++) if (dsec[i]) printf("  second %ld: %ld samples differ\n", i, dsec[i]);
    printf("%ld samples; after the answer our transmit differs from the recording in %ld (first at %.3f s)\n", r.n, diff, first / 8000.0);
    if (txbits) printf("downstream frames decoded %ld, not levels %ld\n", tx_frames, tx_bad);
    if (opt_frames) printf("V.42 frames in: %lu with a good FCS, %lu bad\n", fr_good, fr_bad);
    if (rxbits) fclose(rxbits);
    if (txbits) fclose(txbits);
    v90m_ec_destroy(ec);
    v90m_destroy(m);
    return 0;
}
