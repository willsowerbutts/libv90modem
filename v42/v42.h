/* ITU-T V.42 error-correcting endpoint with V.42 bis or V.44 compression.
 *
 * This is the whole layer between the modem's data mode bit stream and an
 * octet stream user (PPP): detection phase (V.42 7.2.1), LAPM over HDLC
 * framing (clause 8), V.44 or V.42 bis (when negotiated), and the buffered
 * start-stop fallback used when the far end has no error correction.
 *
 * It is a pump with no OS calls, no allocation and no floating point. All
 * state lives in the caller's v42ec_t (roughly 50 kB with the default
 * compile-time limits). The caller:
 *
 *   - calls v42ec_tx_bit() once per transmitted line bit and v42ec_rx_bit()
 *     once per received line bit (or the octet-wise forms, 8 bits per
 *     octet, least significant bit first on the line);
 *   - calls v42ec_tick(ms) as time passes (timers T400, T401, T403);
 *   - moves user data with v42ec_write() / v42ec_read(), both of which may
 *     take less than offered (flow control);
 *   - watches v42ec_state().
 *
 * Function names carry the v42ec_ / v42lapm_ / v42hdlc_ / v42comp_ /
 * v42det_ prefixes rather than a bare v42_ so the library can be linked
 * next to other V.42 implementations (the interop tests do that).
 *
 * Behaviour worth knowing:
 *   - Answerer: mark until the ODP, then the ADP "EC" at least ten times and
 *     on until the originator's flags or first frame arrive. Flags or a
 *     frame without any ODP also start the protocol phase. If T400 passes
 *     with neither, the endpoint goes to V42EC_ASYNC (or disconnects with
 *     V42EC_R_NO_EC when cfg.fallback is 0). Characters that arrived during
 *     the detection phase are then delivered to v42ec_read().
 *   - Originator: ODP until two ADPs or the answerer's flags (an answerer
 *     without the detection phase) are seen, or T400 passes; after "EC" it
 *     sends flags until the answerer's flags arrive (at most 600 line bits)
 *     and then XID (if cfg.lapm.use_xid) and SABME.
 *   - Flow control: v42ec_write() takes nothing once the transmit buffer is
 *     full; the far end is held off with RNR when v42ec_read() is not called
 *     and the receive buffer fills. Nothing is ever dropped in error-corrected
 *     mode. In V42EC_ASYNC there is no flow control: receive overruns are
 *     counted in v42ec_status_t.async_overruns.
 *   - Where both ends offer V.44 and V.42 bis, V.44 is used (V.44 7.3);
 *     the two share their storage here, as only one runs on a connection.
 *   - A V.42 bis or V.44 decoder error releases the connection
 *     (V42EC_R_COMPRESSION).
 *   - MNP (cfg.mnp.enable, answerer): in the detection phase a complete
 *     LR with a good FCS, in start-stop (framing mode 2) or HDLC (mode 3),
 *     starts the MNP link of mnp.h in LAPM's place (v42ec_status_t.protocol);
 *     so does one in HDLC after flags, before LAPM has taken anything. An ODP
 *     first means LAPM. Replies go in the framing the LR came in. T400 is
 *     held, once and at most V42EC_T400_LR_HOLD_MS, while a start-stop
 *     frame that begins as an LR is under way when it runs out (an LR at
 *     300 bit/s). Breaks are
 *     LNs of types 1 to 3; v42ec_release sends LD 255 and is
 *     V42EC_DISCONNECTED at once (wait for v42ec_tx_busy() to be 0 before
 *     dropping the line).
 *   - HST (v42ec_set_link, hst_link.h): a linked answerer hunts for an LR
 *     from the first bit the pump hands over before CONNECTED, holds T400
 *     while the modem has not decided, and on an HST call has a window
 *     (our training's end plus V42EC_HST_WINDOW_MS) in T400's place: no
 *     LR in it ends with V42EC_R_NO_EC, never start-stop. v42ec_reset
 *     keeps the link and an LR already taken (the host's reset at
 *     CONNECTED); v42ec_init starts clean. A caller whose LR carries
 *     0xC0 with bit 0 gets the HST profile of mnp.h (streamlined layouts,
 *     attention codes for the pump, the reversal policy), told to the
 *     pump through the mailbox; no break can be sent there.
 *   - HST through the XID (HST_LINK_XID, hst_link.h): on a linked V.22bis
 *     call the endpoint is the unlinked one, but LAPM may answer the
 *     caller's USR set with ours; the caller's DM (or the pump's carrier
 *     loss) within V42EC_XID_COMMIT_MS commits the call to HST: MNP-HST
 *     replaces LAPM in place, with no LR (mnp_start_xid), data written
 *     before kept; then the HST window as above, ended by the caller's
 *     first frame.
 *   - After V42EC_DISCONNECTED keep calling v42ec_tx_bit() for a few dozen
 *     bits if the line is still up, so a final UA or DM gets out; data
 *     already received stays readable.
 *
 * Typical answer side use:
 *
 *     v42ec_cfg_t cfg; v42ec_t ec;
 *     v42ec_cfg_default(&cfg, 0);          // 0 = answerer
 *     v42ec_init(&ec, &cfg);               // carrier is up: start
 *     for each line bit:  v42ec_rx_bit(&ec, rxbit); txbit = v42ec_tx_bit(&ec);
 *     every millisecond:  v42ec_tick(&ec, 1);
 *     when v42ec_state(&ec) is V42EC_CONNECTED or V42EC_ASYNC:
 *         n = v42ec_write(&ec, data, len);  n = v42ec_read(&ec, buf, max);
 */
#ifndef V90D_V42_H
#define V90D_V42_H
#include <stddef.h>
#include <stdint.h>
#include "v42_hdlc.h"
#include "v42_detect.h"
#include "v42_lapm.h"
#include "v42_comp.h"
#include "v44_comp.h"
#include "mnp.h"
#include "hst_link.h"

/* user data buffers, octets (compile-time) */
#ifndef V42EC_TXBUF
#define V42EC_TXBUF 2048
#endif
#ifndef V42EC_RXBUF
#define V42EC_RXBUF 4096
#endif

enum {
    V42EC_DETECT = 0,       /* detection phase: ODP / ADP exchange */
    V42EC_ESTABLISH,        /* protocol establishment: XID, SABME, UA */
    V42EC_CONNECTED,        /* error-corrected connection up */
    V42EC_ASYNC,            /* fallback: buffered start-stop, no correction */
    V42EC_RELEASING,        /* DISC sent, waiting for the answer */
    V42EC_DISCONNECTED      /* finished; see v42ec_status_t.reason */
};

/* reasons beyond the V42LAPM_R_* values */
#define V42EC_R_NO_EC        16   /* peer has no V.42 and fallback is disabled */
#define V42EC_R_COMPRESSION  17   /* V.42 bis or V.44 decoder reported C-ERROR */
#define V42EC_R_NO_SABME     18   /* answerer: nothing after the detection phase */

/* MNP on, answerer: when T400 runs out while an LR in start-stop is partly
 * received (SYN DLE STX, then an LI of 2..254 and type 1: an LR's start),
 * T400 is held until that frame ends, and at most this long; then
 * start-stop. Any other frame, typed text included, is not waited for. A mode 2 LR at 300 bit/s takes about
 * 1 s (the Courier's, 31 characters), longer than T400. [OURS] */
#define V42EC_T400_LR_HOLD_MS 2000

/* HST link (hst_link.h), state HST_LINK_ON: with no LR, the endpoint ends
 * with V42EC_R_NO_EC this long after the pump says our training is out
 * (`trained`), in T400's place; no start-stop over HST (decision 19) */
#define V42EC_HST_WINDOW_MS 5000
/* HST through the XID (hst_link.h HST_LINK_XID): from our response with
 * our set to the caller's DM (or the pump's carrier loss) at most this
 * long; past it, declined (the HST-XID spec, decision 5) [OURS] */
#define V42EC_XID_COMMIT_MS 3000
/* the longest LR the endpoint keeps for v42ec_reset: an LI of at most 254 */
#define V42EC_LR_CAP 255

/* MNP (V.42 Annex A) beside LAPM: the answerer takes a caller's LR */
typedef struct {
    int enable;             /* answerer: 1 = an LR (either framing) leads to MNP;
                               0 = no MNP, the endpoint is 0.6.0's */
    mnp_cfg_t link;         /* what we offer: k, N401, parameter 8, framing,
                               T401 floor, N400 */
} v42ec_mnp_cfg_t;

typedef struct {
    int originator;         /* 1 = originating DCE, 0 = answering DCE */
    int detect;             /* run the detection phase (7.2.1) */
    int fallback;           /* on detection failure: 1 = async mode, 0 = disconnect */
    int t400_ms;            /* detection phase timer (9.1.1), default 750 */
    int establish_ms;       /* answerer: give up if no SABME arrives this long
                               after the detection phase; 0 = wait for ever */
    int comp_policy;        /* V42COMP_AUTO / _ALWAYS / _NEVER for our encoder
                               (V44COMP_* are the same values) */
    v42lapm_cfg_t lapm;     /* k, N401, V.42 bis, V.44, FCS, T401, T403, N400 */
    v42ec_mnp_cfg_t mnp;
} v42ec_cfg_t;

/* the protocol detection chose: none yet, LAPM (an ODP, flags or a frame
 * that is not an LR), MNP (an LR) or start-stop */
enum { V42EC_PROTO_NONE = 0, V42EC_PROTO_LAPM, V42EC_PROTO_MNP, V42EC_PROTO_ASYNC };

/* the compression procedure in use on the connection */
enum { V42EC_COMP_NONE = 0, V42EC_COMP_V42BIS, V42EC_COMP_V44 };

typedef struct {
    int state, reason;
    int k_tx, k_rx, n401_tx, n401_rx;        /* in force (LAPM) */
    int comp_alg;            /* V42EC_COMP_* */
    int comp_tx, comp_rx;    /* compression agreed, our send / receive side */
    int comp_n2, comp_n7;    /* V.42 bis: codewords, string length */
    int v44_n2_tx, v44_n7_tx, v44_n8_tx;     /* V.44, our encoder: codewords,
                                                string length, history */
    int v44_n2_rx, v44_n7_rx, v44_n8_rx;     /* V.44, our decoder */
    int fcs32;
    size_t tx_queued;        /* written, not yet handed to the line */
    size_t rx_avail;         /* ready for v42ec_read() */
    int unacked;             /* I frames awaiting acknowledgement */
    unsigned long rx_frames, rx_frames_bad;  /* HDLC receiver */
    unsigned long tx_i, tx_i_retx, rx_i, rx_i_dropped;
    unsigned long tx_rej, rx_rej, t401_expiries, violations;
    unsigned long comp_in, comp_out;         /* our encoder: characters, octets */
    unsigned long decomp_in, decomp_out;     /* our decoder: octets, characters */
    unsigned long async_overruns, async_framing;
    int protocol;            /* V42EC_PROTO_* */
    int mnp_framing, mnp_opt, mnp_streamlined;   /* MNP: the framing mode, parameter 8
                                                    agreed, we send HST's streamlined layouts */
    int hst, hst_rates, hst_back300;             /* the HST profile agreed (mnp.h): its rate
                                                    mask and 300 bit/s back channel; else 0 */
    int attn_tx, attn_rx;    /* MNP: the type of the last LN sent, received */
    unsigned long rx_unknown;    /* MNP: valid frames of an unknown type */
    int rx_unknown_id;       /* MNP: the first octet of the last of them */
    int peer_ld_reason;      /* MNP: the reason of the far end's LD, 0 none */
    int peer_busy;           /* the far end cannot take our data now: LAPM's RNR, MNP's credit 0 */
} v42ec_status_t;

typedef struct {
    uint8_t *buf; size_t size, head, len;
} v42ec_ring_t;

/* how the call's HST was agreed (v42ec_get_hst_info): via, V42EC_HST_VIA_*;
 * the caller's 0xC0 flags and rates and 0xF1 (t_), ours (o_), -1 absent;
 * by, HST_XID_BY_* (hst_link.h) on the XID path */
enum { V42EC_HST_VIA_NONE = 0, V42EC_HST_VIA_LR, V42EC_HST_VIA_XID };
typedef struct { int via, t_flags, t_rates, t_f1, o_flags, o_rates, o_f1, by; } v42ec_hst_info_t;

typedef struct v42ec {
    v42ec_cfg_t cfg;
    int state, reason;
    int sub;                 /* detection: 0 = hunting, 1 = answerer sending ADP */
    int hdlc_tx_on;          /* transmitter is in HDLC mode (else start-stop) */
    int want_hdlc, want_async;   /* switch at the next pattern boundary */
    int orig_wait;           /* originator: line bits left before the first frame */
    int reason_override;     /* endpoint reason to report instead of LAPM's */
    int enc_dirty;           /* characters encoded since the last flush */
    int adp_strip;           /* async: still dropping "E NUL" repetitions */
    int brk_tx_pend, brk_tx_opt, brk_tx_len;
    size_t brk_tx_after;     /* written octets that go out before the break */
    int t400, t_est;         /* ms left, negative = stopped */

    v42det_rx_t  det_rx;     /* also the start-stop receiver in async mode */
    v42det_tx_t  det_tx;
    v42async_tx_t atx;
    v42hdlc_tx_t htx;
    v42hdlc_rx_t hrx;
    /* the link: LAPM until detection picks MNP (protocol), which then
     * starts the MNP one in its place */
    union { v42lapm_t lapm; mnp_t mnp; } l;
    union { v42comp_enc_t bis; v44comp_enc_t v44; } enc;    /* the one of comp_alg */
    union { v42comp_dec_t bis; v44comp_dec_t v44; } dec;
    int comp_alg;            /* V42EC_COMP_* */
    int comp_tx, comp_rx;    /* our encoder / decoder is in use */
    unsigned long seen_established, seen_resets;

    v42ec_ring_t txr, rxr;
    uint8_t txbuf[V42EC_TXBUF], rxbuf[V42EC_RXBUF];

    int brk_have, brk_opt, brk_len;
    size_t brk_after;        /* received octets to read before the break */
    unsigned long async_overruns, async_framing;
    /* the line stopped (v42ec_line_stopped) and is not yet back: no new
     * frame is begun; stop_cut: a frame was in flight at the stop, number
     * stop_frames of the transmitter's (htx.frames) */
    int stopped, stop_cut;
    unsigned long stop_frames;

    int protocol;            /* V42EC_PROTO_* */
    int mnp_brk;             /* MNP: our destructive break waits for its LNA; that
                                LNA's reset flushes nothing (mnp.h, Breaks) */
    mnp2_rx_t hunt2;         /* MNP on, detection: the start-stop LR hunter */
    int tx_bps, rx_bps;      /* v42ec_set_rates; 0 = not given */
    int t400_held;           /* MNP on: T400 ran out inside a start-stop frame and
                                was held (V42EC_T400_LR_HOLD_MS) */
    /* the HST link (v42ec_set_link). Per call: hst_call, the modem has
     * said ON (latched: the call is HST to its end); link_none, it has
     * said NONE before any ON (latched: get is not asked again until the
     * next init or reset); hst_win, ms left of the HST window, -1 not
     * started; lr_cap, the LR that started MNP on this HST call (its
     * length, 0 none, and framing; dropped once MNP is connected);
     * agreed_due, the mailbox is still to hear of the LRs' agreement;
     * link_r, the ring's read count at the last poll; tx_seen, a bit has
     * been transmitted since init. v42ec_reset keeps the per-call part
     * only for the reset at this call's CONNECTED (see there). */
    hst_link_get_fn link_get;
    void *link_ctx;
    int hst_call, link_none, hst_win, tx_seen;
    unsigned link_r;
    int lr_cap_len, lr_cap_fr, agreed_due;
    uint8_t lr_cap[V42EC_LR_CAP];
    /* HST through the XID (HST_LINK_XID): xid_call, V42EC_XID_* (v42.c);
     * xid_ms, ms since our set's response went (-1 not yet); hinfo, what
     * was agreed (v42ec_get_hst_info) */
    int xid_call, xid_ms;
    v42ec_hst_info_t hinfo;
} v42ec_t;

/* Fill cfg with defaults for the given role: detection on, fallback on,
 * T400 750 ms, k 15, N401 128, XID used, V.42 bis offered both ways with
 * P1 = min(2048, V42COMP_MAX_CODEWORDS) and P2 = 32, V.44 offered both
 * ways with min(2048, V44COMP_MAX_CODEWORDS) codewords, strings of 255 and
 * a history of min(4096, V44COMP_MAX_HISTORY), 16-bit FCS,
 * T401 1000 ms, N400 10, T403 off. */
void   v42ec_cfg_default(v42ec_cfg_t *cfg, int originator);
/* Start. Call when the modem reports its data mode is up (7.2). A clean
 * start: no HST link. */
void   v42ec_init(v42ec_t *e, const v42ec_cfg_t *cfg);
/* Start again with cfg (e from v42ec_init), keeping the HST link. With
 * cfg->mnp.enable 0 (or an originator), or without a link, it is
 * v42ec_init: unlinked. The ring's unread bits are the pump's and stay.
 * The HST call in progress (an LR already taken, which is answered again,
 * and the window, which keeps counting from our training's end) is kept
 * only for the reset at that call's CONNECTED: get says ON now, nothing
 * has been transmitted since v42ec_init or the last reset, and the
 * mailbox is the one polled before (its ring has not gone back: the pump
 * starts each call with a zeroed mailbox). Otherwise nothing of an
 * earlier call is kept. A frame half-received before the reset is lost
 * (the caller sends its LR again within the window). The rates of
 * v42ec_set_rates are forgotten (the pump's come again). */
void   v42ec_reset(v42ec_t *e, const v42ec_cfg_t *cfg);
/* Link to an HST pump (hst_link.h): get(ctx, &state) is called from
 * v42ec_tx_bit, v42ec_rx_bit, v42ec_tick and v42ec_reset. NULL get
 * unlinks and changes nothing else; so does MNP off (cfg.mnp.enable 0, or
 * an originator): nothing is linked. Linking starts the endpoint again,
 * as v42ec_init with its configuration (the link is for a call the modem
 * has not decided yet): nothing of an earlier call is kept. Linked, the
 * endpoint holds T400 while the state is HST_LINK_UNDECIDED; from
 * HST_LINK_NONE on it is the unlinked one (T400 counted from there, get
 * not asked again in this call); once HST_LINK_ON has been seen the call
 * is HST to its end: it drains the pre-connect ring into its receive
 * path, writes the LRs' agreement into the mailbox, takes the pump's
 * rates for T401 when they change, and has the HST window in T400's
 * place (no start-stop: NO_EC; fallback does not apply; a later state
 * other than ON starts the window at once if it has not started). */
void   v42ec_set_link(v42ec_t *e, hst_link_get_fn get, void *ctx);
/* 1 when linked */
int    v42ec_linked(const v42ec_t *e);

/* Line side, one bit at a time. */
int    v42ec_tx_bit(v42ec_t *e);
void   v42ec_rx_bit(v42ec_t *e, int bit);
/* Line side, octets of 8 line bits, least significant bit first. */
void   v42ec_tx_octets(v42ec_t *e, uint8_t *buf, size_t n);
void   v42ec_rx_octets(v42ec_t *e, const uint8_t *buf, size_t n);

/* Time. */
void   v42ec_tick(v42ec_t *e, unsigned ms);
/* The modem has stopped carrying data (a retrain, a rate renegotiation;
 * V90M_EV_DATA_STOPPED): the frame in flight, if any, is noted, and no new
 * frame is begun until the line is back. Optional: without it
 * v42ec_line_restored() only polls. */
void   v42ec_line_stopped(v42ec_t *e);
/* The modem carries data again (V90M_EV_DATA_MOVING). After
 * v42ec_line_stopped(): the frame that was in flight at the stop is
 * aborted if it is still not out (its head went before the stop, its tail
 * would come after: the far end cannot take it), and the next frame is
 * opened by two whole flags (an x2 rate change resumes after fill ones,
 * with our last flag cut); frames begun later are not touched. In any case
 * LAPM polls if frames are unacknowledged (v42lapm_line_restored()). */
void   v42ec_line_restored(v42ec_t *e);

/* The line's rates in bit/s, ours and the far end's (each > 0): MNP's
 * T401 and T404 are computed from them (A.7.5.1, Table A.10); until they
 * are given, or before MNP starts, 2400. Kept across MNP's start, taken
 * again at each call (a rate change); LAPM's timers are the configured
 * ones. -1 for a rate <= 0, nothing changed. */
int    v42ec_set_rates(v42ec_t *e, int tx_bps, int rx_bps);

/* User side. v42ec_write() returns how many octets were taken (0..len);
 * data written before the connection is up is held. v42ec_read() returns
 * how many octets were delivered (0..max). */
size_t v42ec_write(v42ec_t *e, const uint8_t *data, size_t len);
size_t v42ec_write_space(const v42ec_t *e);
size_t v42ec_read(v42ec_t *e, uint8_t *data, size_t max);
size_t v42ec_read_avail(const v42ec_t *e);
/* True when everything written has been sent and, in error-corrected
 * mode, acknowledged by the far end. */
int    v42ec_tx_idle(const v42ec_t *e);
/* True while a frame (an MNP frame due from the link included) has not
 * completely left the transmitter, in either framing. */
int    v42ec_tx_busy(const v42ec_t *e);

/* Orderly release (7.7): DISC is sent; unsent data is discarded, so wait
 * for v42ec_tx_idle() first if it matters. In async mode it just stops. */
void   v42ec_release(v42ec_t *e);
/* The line is gone: stop at once, without a word to the far end, in every
 * state (V42EC_DISCONNECTED with V42LAPM_R_LOCAL on return). A UA or DM
 * already owed may still go out while v42ec_tx_bit() is called; nothing
 * else does, and data already received stays readable. */
void   v42ec_abort(v42ec_t *e);

/* Break (7.4, 7.5): opt is one of V42_BRK_*, len10ms the length in units of
 * 10 ms (0 = default). Send returns 0, or -1 if not possible now. Get
 * returns 1 once per received break, in sequence with v42ec_read() data for
 * the in-sequence kind. */
int    v42ec_send_break(v42ec_t *e, int opt, int len10ms);
int    v42ec_get_break(v42ec_t *e, int *opt, int *len10ms);

int    v42ec_state(const v42ec_t *e);
void   v42ec_get_status(const v42ec_t *e, v42ec_status_t *st);
/* how HST was agreed on this call: via V42EC_HST_VIA_NONE (none yet, or
 * not HST) with every value -1 and by 0; else the values the exchange
 * carried (an absent one -1) */
void   v42ec_get_hst_info(const v42ec_t *e, v42ec_hst_info_t *h);

#endif
