/* libv90modem: a software voice-band data modem (V.92, V.90, V.34, V.32bis,
 * V.22bis, V.22, V.21, Bell 212A, Bell 103, V.8) with V.42 error control
 * (LAPM, V.42bis, V.44). Both roles: answering (for V.90 / V.92 the digital,
 * server side) and calling (for V.90 / V.92 the analogue, client side). The
 * calling role has been tried in simulation and against this library's own
 * answerer only, never against a real modem.
 * SPDX-License-Identifier: GPL-2.0-only
 *
 * The API is NOT stable before version 1.0: any 0.x release may change it.
 *
 * Rules the library keeps: C99, fixed-point arithmetic in the signal path, no
 * memory allocation after v90m_create() / v90m_ec_create(), no global state
 * (any number of modems in one process, one thread per object at a time).
 *
 * The line: 8000 samples per second, at a G.711 codec. The digital (V.90 /
 * V.92 server) side needs the codec's exact codewords on the line, so the
 * modem sends codewords, not linear samples, wherever a PCM modulation may
 * be offered.
 *
 * Data: the modem is a synchronous bit pump. Once connected, it calls getbit
 * for every bit it transmits and putbit for every bit it receives, from
 * inside v90m_process_*(), at the moment the bit is needed or decided. V.42
 * (below) or a start-stop framer sits on that pump. Callbacks (getbit,
 * putbit, on_event) are only ever made from inside v90m_process_*() on the
 * calling thread.
 *
 * What a callback may do to the modem that calls it: v90m_retrain, v90m_renegotiate,
 * v90m_cleardown, v90m_get_state, v90m_get_stats, v90m_get_diag,
 * v90m_get_v34_cap, v90m_get_restarts, v90m_get_k56, v90m_get_qc (and anything on another object: every v90m_ec_* and
 * v90m_async_* function).
 * v90m_reset returns V90M_ESTATE and changes nothing. v90m_destroy takes effect at the end of
 * the sample under way: no event after it, the rest of the block is
 * silence (linear 0, mu-law 0xFF, A-law 0xD5), the modem is freed (when it
 * came from v90m_create) and v90m_process_* returns V90M_OK. After a
 * v90m_destroy from getbit or putbit the rest of that sample still calls
 * getbit and putbit with the host's user pointer: free the user object
 * (a v90m_ec_t, a v90m_async_t) only after v90m_process_* returns, and
 * never from a callback of a modem that goes on. v90m_init on the modem's
 * own memory is not allowed.
 *
 * NULL: every function checks the object it is given (and the struct that
 * v90m_get_state, v90m_get_stats, v90m_get_diag, v90m_get_v34_cap,
 * v90m_get_restarts, v90m_get_k56, v90m_get_qc and v90m_ec_get_status fill): with NULL a function returning int returns V90M_EINVAL, one
 * returning size_t or unsigned long 0, a void one does nothing. Except the four called for
 * every bit, v90m_ec_tx_bit, v90m_ec_rx_bit, v90m_async_getbit and
 * v90m_async_putbit: their object must not be NULL. */
#ifndef V90MODEM_H
#define V90MODEM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define V90M_VERSION_MAJOR 0
#define V90M_VERSION_MINOR 7
#define V90M_VERSION_PATCH 4
/* "0.7.4": the version of the library linked in (may differ from the header) */
const char *v90m_version(void);

/* error codes (negative returns) */
#define V90M_OK        0
#define V90M_EINVAL   -1    /* a NULL or misaligned argument, or a configuration value out of range */
#define V90M_ENOTSUP  -2    /* a combination not implemented in this version (see v90m_role and
                               the V90M_MOD_* rules) */
#define V90M_ENOMEM   -3    /* create could not allocate, or init was given too little memory */
#define V90M_ESTATE   -4    /* not possible in the present state of the call */

/* ------------------------------------------------------------------ G.711
 * Codeword <-> linear on the scale of V.90 Table 1 (16-bit, the scale the
 * modem works in). alaw: 0 = mu-law, 1 = A-law. */
uint8_t v90m_g711_encode(int alaw, int16_t linear);    /* nearest codeword */
int16_t v90m_g711_decode(int alaw, uint8_t codeword);

/* ------------------------------------------------------------------ modem */
typedef struct v90m v90m_t;

/* The calling role (V90M_ROLE_ORIGINATE) starts when the far end has
 * answered; dialling and call progress are the owner's. Every modulation of
 * the calling role has been tried in simulation and against this library's
 * own answerer only.
 *  - V.21, V.22, V.22bis, V.32bis, V.34: after V.8, or without it after a
 *    pre-V.8 answer tone (V.22bis, V.21; V.32bis Annex A).
 *  - V.90 (V90M_MOD_V90) as the analogue modem. It needs the received samples
 *    linear as the line delivers them (v90m_process_linear or _lin_rx): a
 *    G.711 quantiser on our side would bury the PCM downstream in its noise.
 *    It retrains (either end asks: v90m_retrain, or the answerer's Tone B)
 *    and renegotiates the rate (the answerer's, and its own when its
 *    receiver's error moves far from what the rate was chosen for; a retrain
 *    when the line's level moved or the receiver is lost).
 *  - V.92 (V90M_MOD_V92, only with V90M_MOD_V90: V90M_ENOTSUP without it):
 *    PCM upstream when the answerer offers it in Phase 2, V.90 otherwise;
 *    full start-up, retrains and rate renegotiation as V.90's. No quick
 *    connect, short Phase 2 or modem-on-hold.
 *  - Bell 103 and Bell 212A: see V90M_MOD_BELL103 below. */
typedef enum {
    V90M_ROLE_ANSWER = 0,       /* the called modem */
    V90M_ROLE_ORIGINATE = 1     /* the calling modem (see above) */
} v90m_role;

/* modulations offered (v90m_cfg.modulations) */
#define V90M_MOD_V21     0x0001u
#define V90M_MOD_V22     0x0002u     /* V.22 and V.22bis */
#define V90M_MOD_V32BIS  0x0004u     /* V.32bis and V.32 (both roles) */
#define V90M_MOD_V34     0x0008u     /* (both roles) */
#define V90M_MOD_V90     0x0010u     /* answering: the digital (server) side; calling: the analogue
                                        (client) side */
#define V90M_MOD_V92     0x0020u     /* with V90M_MOD_V90 (alone: V90M_ENOTSUP): PCM upstream on
                                        offer (answering), or asked for (calling); not in the
                                        defaults */
/* Not in the defaults, either role. Answering: Bell 212A only with V90M_MOD_V22
 * (without: V90M_ENOTSUP). Bell 103: a caller without V.8
 * that sends 1270 Hz (the Bell 103 mark) gets 300 bit/s FSK on 2225 / 2025
 * Hz, start-stop and no error control as in V.21. Bell 212A, with
 * V90M_MOD_V22: when the V.22bis answer sequence has gone unanswered for 4 s
 * by a caller without V.8, 2225 Hz (the Bell answer tone) in place of the
 * unscrambled ones for 4 s; a caller that then starts as V.22 does is a
 * Bell 212A call at 1200 bit/s. */
/* Calling (tried in simulation and against this library's own answerer
 * only; the 212A handshake follows V.22 and was not checked against a Bell
 * 212A specification): V.8 cannot offer Bell, so it is what the caller does
 * when no V.8 comes about; a V.8 exchange that finds nothing in common does
 * not fall back to Bell. In this order: ANSam with a V.8 modulation also on
 * offer -> V.8 as ever. 2225 Hz (the Bell answer tone, within some 10 Hz) before any
 * 2100 Hz tone, or after ANS (V.25) -> Bell 212A if offered, else Bell 103.
 * Only Bell on offer: after ANSam or ANS we stay silent and listen; 2225 Hz
 * -> Bell 212A (else 103); with 103 alone, 150 ms of a carrier in the Bell
 * answer channel (2025..2250 Hz, a V.22 answerer's unscrambled ones
 * included, 2100 Hz not) -> Bell 103; with 212A too, 6 s of that carrier
 * without 2225 Hz -> Bell 103. A Bell 212A start that gets no 1200 bit/s
 * answer in 3 s -> Bell 103, if offered. Bell 212A is V.22 at 1200 bit/s
 * (no retrain); Bell 103 is 300 bit/s FSK (mark 1270 / space 1070 Hz out,
 * 2225 / 2025 Hz in), start-stop and no error control as in V.21. Neither
 * has a cleardown signal. */
#define V90M_MOD_BELL103  0x0040u
#define V90M_MOD_BELL212A 0x0080u
/* Answering only (calling: V90M_ENOTSUP), with V90M_MOD_V34 (without:
 * V90M_ENOTSUP), not in the defaults: x2, U.S. Robotics' 56k of 1997, as
 * its server. Offered on a mu-law line to a caller whose V.8 CM offers V.34
 * and no PCM: the JM and INFO0a of an x2 server. A caller that does not
 * take it up still gets V.34, but sees that JM (carrier inverted after
 * each JM) and INFO0a, not those it would get without x2; not yet tried
 * on a live non-x2 V.34 call. A
 * client that does take it up (its marker after our L1) has no way back to
 * V.34: if the x2 start-up does not reach data mode, or a rate change the
 * client asks for in data mode cannot be served (an index outside 1..15,
 * a pad other than none, 3 or 6 dB) or does not complete, the call ends
 * with V90M_END_X2_FAILED. In data mode (V90M_CONN_X2) tx_bps is the
 * downstream payload rate (32000 to 56000: what the client asks for, at
 * the start-up and in each rate change) and rx_bps the client's V.34
 * upstream (it may change in the client's rate change); USR's CONNECT
 * figure is one step of 1333 above it. */
#define V90M_MOD_X2       0x0100u
/* Answering only (calling: V90M_ENOTSUP), with V90M_MOD_V34 (without:
 * V90M_ENOTSUP), not in the defaults; experimental: K56flex (Rockwell and
 * Lucent, 1997) as its server. Offered on a mu-law line, in V.8bis before
 * V.8: at least 400 ms of silence after answering, CRe, and to a caller
 * that answers with CRd, a CL with the K56flex block; a caller whose MS
 * carries the block gets ACK(1), and K56flex is agreed (x2, offered too, is
 * then not offered in that call). V.8 follows in every case and chooses the
 * modulation as without K56flex: a caller whose CM offers PCM while V.90
 * is offered gets V.90. Every caller hears our answer tone later than
 * without K56flex: 1.79 s for a caller without V.8bis, about 3.8 s for a
 * V.8bis caller without K56flex (CRd, no MS), about 3.4 s for a K56flex
 * client (measured in the simulator). An agreed client whose INFO1c asks
 * for K56flex, with 3200 baud chosen for its upstream, gets our INFO1a
 * flagged: there is no way back to V.34 after it. If the K56flex start-up,
 * or a rate renegotiation or retrain of the client's, does not complete,
 * or the client retrains a third time in a row, the call ends with
 * V90M_END_K56_FAILED; we start neither a renegotiation nor a retrain.
 * Only the client's tone B in data mode is followed as a retrain: one sent
 * during a training (after a failed training) is not, and that training
 * ends at its time limit with V90M_END_K56_FAILED. In
 * data mode (V90M_CONN_K56FLEX) tx_bps is the downstream payload rate
 * (32000 to 56000 in steps of 2000, the figure a Rockwell modem prints)
 * and rx_bps the client's V.34 upstream. */
#define V90M_MOD_K56      0x0200u
/* Answering only (calling: V90M_ENOTSUP), needs no other bit, not in the
 * defaults: HST, U.S. Robotics' asymmetric modem (a fast forward channel
 * and a 450 or 300 bit/s back channel, MNP error control), as its answering
 * side. Offered only when an MNP endpoint is linked to the modem with
 * v90m_ec_link_hst before it decides (the end of ANSam); a modem without
 * the link answers as without HST. A caller that sends neither CM nor AA
 * during our answer tone is listened to for its back channel for 650 ms
 * after it (up to 2 s while 250-500 Hz energy is there): heard, HST
 * (V90M_CONN_HST: tx_bps 9600 at CONNECTED, the best rate both ends agree
 * after MNP's LRs from the retrain that follows, rx_bps 450 or 300); not
 * heard, V.22bis or V.21 as without HST, that much later (max_down_bps
 * 1..4799: not offered, see there). Callers that send
 * CM or AA are answered exactly as without HST. A call that took HST up
 * and has no MNP link within 15 s ends with V90M_END_HST_FAILED. In data
 * mode no HST call stays up without the far modem's signal for more than
 * 12 s (V90M_END_LOST); the far modem's MNP LD ends it with
 * V90M_END_CLEARDOWN_FAR once its carrier goes (2 s at most); ours is
 * v90m_ec_release, v90m_ec_tx_busy 0 (at most 1 s), then v90m_cleardown. */
#define V90M_MOD_HST      0x0400u
/* Bits 0-15 of .modulations are modulations (V90M_MOD_*); bits 16 and up
 * are options (V90M_OPT_*), never modulations. */
/* Not a modulation (added in 0.6.2): an option bit in .modulations, off by
 * default. Answering, V.34 (and V.34 selected by a V.90 caller's INFO1a):
 * cap our V.34 transmit at the caller's own INFO1 projection. Our MP's
 * maximum transmit rate is then the lower of max_down_bps and the caller's
 * projection for it (INFO1c, or INFO1a bits 30:33, at the symbol rate in
 * use), at start-up and at every retrain; V.34 takes the lower of the two
 * MPs, so a caller whose MP asks for more than its own line probe gets
 * what the probe said. Without it our MP offers max_down_bps (or all the
 * engine can), as in 0.6.1. Meant to be set per call by a host that has
 * seen a caller's box ask above its own projection and fail error control
 * (v90m_get_v34_cap; docs/answering.md). Calling: ignored. */
#define V90M_OPT_V34_TX_CAP 0x10000u
/* Not a modulation (added in 0.7.2): an option bit, off by default.
 * Answering, with V90M_MOD_K56: our V.8bis CL offers K56flex version 2
 * alone (the version octet 0x42, as 0.7.1 did) instead of versions 1 and
 * 2 (0x43, the default from 0.7.2 on), and every K56flex selection is
 * acknowledged, as in 0.7.1: the whole of 0.7.1's K56flex exchange. For a
 * host that must answer as 0.7.1 did (a recording of a K56flex call made
 * with 0.7.1, replayed; a client that turns out to dislike 0x43).
 * V90M_OPT_K56_V1 then changes nothing. Calling: ignored. */
#define V90M_OPT_K56_V2_ONLY 0x20000u
/* Not a modulation (added in 0.7.2): an option bit, off by default, and
 * EXPERIMENTAL. Answering, with V90M_MOD_K56: a client that selects
 * K56flex version 1 (an early Rockwell pump: the WebTV Plus) is
 * acknowledged and K56flex's start-up runs as it does for version 2. Our
 * start-up and data mode are version 2's; what version 1 differs in on
 * the line is not known (docs/answering.md), and such a call may fail in
 * training (V90M_END_K56_FAILED, past the point where V.34 could still be
 * had). Without it a version-1 selection is declined (V.8bis NAK(3)) and
 * the call goes on as without K56flex, V.8 then V.34 or V.90
 * (v90m_get_k56). Meant for a test number only. Calling: ignored. */
#define V90M_OPT_K56_V1 0x40000u
/* Not a modulation (added in 0.7.4): an option bit, off by default.
 * Answering, with V90M_MOD_V92: a caller's V.92 Quick Connect request
 * (QC1a, V.92 8.2.1) is not taken; the call starts with V.8 as in 0.7.3,
 * whatever the caller sent before its CM. Without it Quick Connect is part
 * of V.92: a QC1a heard during our answer tone ends V.8 at once, short
 * Phase 1 (QCA1d, QTS, ANSpcm, the caller's TONEq) replaces the rest of
 * V.8, and a caller that does not complete it within 2 s gets our answer
 * tone again and V.8 (V.92 9.2.4). A safety valve per port, and what a
 * replay of a call answered by 0.7.3 or earlier needs (v90m-replay -Q).
 * 0x80000 is kept free. Calling: ignored. */
#define V90M_OPT_NO_QC 0x100000u

/* the modulation of a connection (v90m_state.modulation) */
typedef enum {
    V90M_CONN_NONE = 0, V90M_CONN_V21, V90M_CONN_V22, V90M_CONN_V22BIS,
    V90M_CONN_V90, V90M_CONN_V34, V90M_CONN_V32BIS, V90M_CONN_V92,
    V90M_CONN_BELL103,          /* appended: the values above stay as they were */
    V90M_CONN_BELL212A,         /* V.22 at 1200 bit/s begun on the 2225 Hz Bell answer tone */
    V90M_CONN_X2,               /* (appended) x2: PCM downstream, V.34 upstream */
    V90M_CONN_K56FLEX,          /* (appended) K56flex: PCM downstream, V.34 upstream */
    V90M_CONN_HST               /* (appended) HST: tx_bps the channel we send on, rx_bps the
                                   one we receive (they swap at a channel reversal) */
} v90m_conn;

typedef int  (*v90m_getbit_fn)(void *user);             /* next bit to send, 0 or 1 */
typedef void (*v90m_putbit_fn)(void *user, int bit);    /* a bit received */

/* State changes, reported from inside v90m_process_*() right after the sample
 * at which they happened, before the next one is processed. */
typedef enum {
    V90M_EV_CONNECTED = 1,      /* data mode reached: v90m_state has the modulation and rates */
    V90M_EV_RATES,              /* the rates or the modulation changed (renegotiation, retrain) */
    V90M_EV_DATA_STOPPED,       /* data stopped moving (retrain, rate renegotiation) */
    V90M_EV_DATA_MOVING,        /* data moves again both ways (error control: say so to V.42) */
    V90M_EV_ENDED               /* the modem stopped: see v90m_state.end */
} v90m_event;
typedef void (*v90m_event_fn)(void *user, v90m_event ev);

/* What V.34 does when the received SNR falls suddenly in data mode: too low
 * for the rate for about a second, and 6 dB or more below what it was lately.
 * The echo cancellers do not adapt in data mode. An echo that moves, as when
 * a VoIP jitter buffer grows by a packet, is no longer cancelled, and a lower
 * rate does not mend that. A slower decline renegotiates, whichever this is. */
typedef enum {
    V90M_ECHO_RENEGOTIATE = 0,  /* renegotiate to a lower rate, as 0.7 did: the cancellers are
                                   trained again only if the far end retrains. For lines whose
                                   echo cannot move */
    V90M_ECHO_RETRAIN,          /* retrain (some 8 s), also when a renegotiation's training
                                   fails (which would end the call). For paths whose echo can
                                   move. Also when the SNR has stayed 6 dB or more below the
                                   call's best, and too low for the rate it gave, for 30 s. A
                                   retrain that did not mend what it was for holds the next off
                                   for 1 minute, doubling up to 16. And a receive rate lowered
                                   goes back up, to no more than training gave, once the SNR
                                   has allowed it for 10 s (a minute, doubling, after a raise
                                   that did not hold) */
    V90M_ECHO_SEARCH            /* search for where the echo is now, up to 40 ms either way and
                                   over 0.2 to 2 s, move its canceller there and put the receiver
                                   back as it was, all without a word to the far end: some 1 s of
                                   bad data. A packet lost on its way to us moves the echo too,
                                   and is made up for. A host that fills a packet that did not
                                   come with samples at 0 says where to look: one such slot
                                   later, as when the path to us grew by a packet. With the
                                   echo where it was (noise), a
                                   renegotiation, at a lower rate if need be. Where that does not
                                   do, as V90M_ECHO_RETRAIN. While it searches, some 22 M ARMv5
                                   instructions a second more */
} v90m_echo_recovery;

#define V90M_TX_LEVEL_MAX 16384     /* v90m_cfg.tx_level: x 181/128 (the tones' peak) fits 16 bits */

typedef struct {
    v90m_role      role;
    unsigned       modulations;     /* V90M_MOD_*; default all but V.92 and Bell. Either role:
                                       at least one (0 gives V90M_EINVAL), and V.92 only with
                                       V.90 (else V90M_ENOTSUP) */
    int            alaw;            /* the codec's law: 0 mu-law, 1 A-law */
    int            codec_linear_rx; /* answering: 1 = the codec receives in 16-bit linear, with no
                                       G.711 quantiser on the receive path (V.92 then designs the
                                       upstream constellation without its share of the noise);
                                       0 = the received samples went through G.711, also when
                                       they are handed over as linear values. Calling: unused */
    int            tx_level;        /* transmit RMS outside PCM modes, 16-bit units, 0 ..
                                       V90M_TX_LEVEL_MAX (else V90M_EINVAL); default 3000. Near
                                       the top the peaks of V.34-family signals clip: a calling
                                       V.90 modem's V.34 upstream at 15360 or 16384 goes over
                                       full scale some tens of samples a call, and whether its
                                       B1 gets through depends on the upstream rate the answerer
                                       picks (docs/api.md); 15360 is the level tested to connect */
    int            max_tx_code;     /* answering, V.90 / V.92: the most downstream power the caller
                                       may ask for, -0.5 dBm0 less 0.5 dB per step, 1..31;
                                       0 = 23 (-12 dBm0). Calling: unused (0..31 accepted) */
    int            max_down_bps;    /* rate ceilings, bit/s, >= 0; 0 = none. max_down caps what we */
    int            max_up_bps;      /* send, max_up what we receive (named from the answering, server
                                       side), in V.34, V.90 and V.92, either role: V.92's PCM upstream
                                       (up to 48000) under max_up answering, max_down calling; 33600
                                       holds it at 33333. V.32bis (either role): one rate both ways,
                                       under the lower of the two. V.21, V.22, V.22bis, Bell: unused.
                                       With x2 or K56flex, max_up 1..2399 is V90M_EINVAL (their
                                       V.34 upstream starts at 2400). HST (answering): max_down
                                       1..4799 (under its lowest rate) and HST is not offered,
                                       the modem answers as without V90M_MOD_HST; from 4800 the
                                       call still opens at 9600, and from the retrain after
                                       MNP's LRs on our forward rate is the best agreed one under
                                       max_down; the far end's forward channel (after a
                                       reversal) is held under max_up, at least 4800. A plain
                                       MNP agreement (the caller's LR with no HST rate in
                                       common) has no retrain: it stays at 9600 for the call */
    int            echo_delay;      /* samples from a sample leaving to its echo starting back (the
                                       driver's buffering), >= 0; -1 = measure it in every start-up.
                                       Calling V.90 / V.92: never measured, used as given, 0 .. 511
                                       (-1 is taken as 0, more as 511) */
    v90m_echo_recovery echo_recovery; /* V.34, either role; V90M_EINVAL if none of them.
                                       Default V90M_ECHO_SEARCH */
    v90m_getbit_fn getbit;
    v90m_putbit_fn putbit;
    v90m_event_fn  on_event;        /* may be NULL: poll v90m_get_state() instead */
    int            send_ci;         /* calling: send CI before the answer tone (V.8 7.1) */
    void          *user;            /* passed to getbit, putbit and on_event */
} v90m_cfg;

/* Memory for v90m_init() / v90m_ec_init() / v90m_async_init() as part of a
 * struct of the caller's (nothing allocated at all): upper bounds of
 * v90m_mem_size() and the others for this version, on every platform. They
 * change with the version; the init functions check the length given. */
#define V90M_MEM_SIZE        (120u * 1024u)
#define V90M_EC_MEM_SIZE     (50u * 1024u)
#define V90M_ASYNC_MEM_SIZE  2048u
/* alignment for that memory:  union { v90m_align a; uint8_t b[V90M_MEM_SIZE]; } mem; */
typedef union { long double ld; double d; int64_t i; void *p; void (*f)(void); } v90m_align;

/* Answering, the default modulations, tx_level 3000, echo_delay -1, the
 * rest 0 or NULL. */
void     v90m_cfg_default(v90m_cfg *cfg);
/* One modem. The only allocation the library makes for it. NULL on failure,
 * with *err (err may be NULL): V90M_EINVAL (cfg NULL or a value out of
 * range), V90M_ENOTSUP, V90M_ENOMEM; V90M_OK otherwise. */
v90m_t  *v90m_create(const v90m_cfg *cfg, int *err);
/* Or in memory of the caller's, at least v90m_mem_size() octets, aligned for
 * any type (nothing is allocated; v90m_destroy() then frees nothing, but
 * still ends an HST link: call it before the memory is reused). Errors
 * as v90m_create, and V90M_EINVAL for mem NULL or misaligned, V90M_ENOMEM
 * for len too small. */
size_t   v90m_mem_size(void);
v90m_t  *v90m_init(void *mem, size_t len, const v90m_cfg *cfg, int *err);
/* Back to the start of a new call (the line went off-hook), same memory, the
 * role and everything else from cfg. V90M_OK; or V90M_EINVAL (m or cfg NULL,
 * a value out of range), V90M_ENOTSUP, or V90M_ESTATE (from a callback of
 * m's), the modem left as it was. */
int      v90m_reset(v90m_t *m, const v90m_cfg *cfg);
void     v90m_destroy(v90m_t *m);           /* NULL is fine; from a callback: see the top */

/* The line: n received samples in, n samples to send out. Any n, 1
 * included: the result does not depend on how the samples are cut into
 * blocks. Use one of the three for a call:
 *   _g711     codewords in, codewords out: the interface for a codec, and the
 *             one V.90 / V.92 need (the far end decodes our exact codewords)
 *   _lin_rx   a receive side in 16-bit linear (Table 1 scale: what
 *             v90m_g711_decode gives), codewords out; V.90 / V.92 work too
 *   _linear   linear both ways (a PCM modulation then sends the linear value
 *             of its codewords)
 * Return V90M_OK, or V90M_EINVAL (m NULL, or rx or tx NULL with n > 0).
 * A v90m_destroy from a callback ends the block early (see the top). */
int      v90m_process_g711(v90m_t *m, const uint8_t *rx, uint8_t *tx, size_t n);
int      v90m_process_lin_rx(v90m_t *m, const int16_t *rx, uint8_t *tx, size_t n);
int      v90m_process_linear(v90m_t *m, const int16_t *rx, int16_t *tx, size_t n);

/* Ask for a retrain. Answering: in data mode of V.92, V.90, V.34, V.32bis,
 * HST (holding the fast channel our short training; holding the back
 * channel our MNP attention 0x2R at the rate in force, the far modem's
 * training answering it) (x2, K56flex: V90M_ESTATE). Calling: once connected in V.22bis at 2400 bit/s, V.32bis, V.34, V.90,
 * V.92. V90M_OK, or V90M_ESTATE (none of those, or one under way).
 * Calling V.90 / V.92: 70 ms of silence and Tone A, Phase 2 to data mode
 * again (some 7 to 11 s); also during a rate renegotiation; V90M_ESTATE when
 * one is under way or three have run without a minute of data mode between
 * them. A retrain that fails, or one more due past that limit (the far end's,
 * or one the receiver needs), ends the call with V90M_END_RETRAIN_FAILED
 * (the receiver's after a cleardown, V.90 9.7 / V.92 9.11). */
int      v90m_retrain(v90m_t *m);
/* Ask for a rate renegotiation (added in 0.8.0): V.34 in data mode, either
 * role, and the V.90 / V.92 caller; the rates within the limits as they are.
 * Some 0.5 s without data, where a retrain takes 8; it begins both ends'
 * frames again, as for a receiver at the far end that has lost its place in
 * ours and decodes nothing right while it stays locked. V90M_OK, or
 * V90M_ESTATE (another modulation, not in data mode, or one under way). */
int      v90m_renegotiate(v90m_t *m);
/* Hang up, telling the far modem where the modulation has a way to (V.90
 * 9.7, V.92 9.11, V.34 11.7, either role): V90M_OK when that has begun
 * (V90M_EV_ENDED follows within a fraction of a second; V.92 answering: the
 * cleardown is a rate sequence with data rate 0, drn = 0, and a caller that
 * does not acknowledge it is given up to 3.5 s); V90M_ESTATE when
 * there is nothing to send (V.21, V.22, V.22bis, V.32bis, Bell, or not in
 * data mode): just stop calling v90m_process_*. HST (answering; the host
 * has released its endpoint and waited for v90m_ec_tx_busy 0 first): the
 * host's bits 30 ms more holding the fast channel, 200 ms holding the back
 * one, so that MNP's LD reaches the far modem, then both carriers stop and
 * the call ends; V90M_OK. x2 and K56flex (answering,
 * in data mode or a rate change): V90M_OK, and the call ends at once with
 * nothing sent. */
int      v90m_cleardown(v90m_t *m);

typedef enum {
    V90M_END_NONE = 0,
    V90M_END_FAILED,            /* no connection was made (start-up failed) */
    V90M_END_LOST,              /* the connection was lost (any loss once connected but
                                   those below) */
    V90M_END_CLEARDOWN_FAR,     /* the far modem cleared down */
    V90M_END_CLEARDOWN_OURS,    /* after v90m_cleardown() */
    V90M_END_NO_ANSWER_TONE,    /* calling only: no answer tone came */
    V90M_END_NO_JM,             /* calling only: ANSam came, but no JM in answer to CM (V.8) */
    V90M_END_NO_COMMON,         /* V.8 found no modulation in common with the far modem */
    V90M_END_RETRAIN_FAILED,    /* (appended) V.90 / V.92, V.34 (either role):
                                   a retrain failed (in its Phase 2, 3 or 4), or one
                                   more was due past the limit
                                   (see v90m_retrain); answering x2: the client asked for
                                   a retrain in data mode or in its rate change (its
                                   Tone A), which x2 cannot serve; answering HST,
                                   holding the back channel at the lowest agreed rate:
                                   3 failed retrains within 10 s, or the 4th lost data
                                   mode within 30 s */
    V90M_END_X2_FAILED,         /* (appended) answering: the client took up x2 (its marker
                                   came) and the x2 start-up, or a rate change of
                                   the client's, did not complete */
    V90M_END_K56_FAILED,        /* (appended) answering: K56flex was agreed and its start-up
                                   went past the point of no return (our INFO1a), and
                                   the start-up, or a rate change or retrain of the
                                   client's, did not complete, or the client retrained
                                   a third time in a row */
    V90M_END_HST_FAILED         /* (appended) answering: an HST call had no MNP link
                                   within its limit (a host that did not clear down
                                   when the endpoint gave up) */
} v90m_end;

/* Cheap; fine to read after every sample. Also after the end: end says why. */
typedef struct {
    int        connected;       /* data mode reached, and kept through retrains */
    int        moving;          /* user data moves both ways now */
    int        retraining;      /* a retrain is under way; 0 in a rate renegotiation */
    v90m_conn  modulation;      /* in force (during a retrain: the one before) */
    int        tx_bps, rx_bps;  /* our transmit / receive rate (rx = tx where symmetric) */
    int        used_v8;         /* the far modem spoke V.8 */
    int        odp_bypass;      /* answering, V.92 9.3.1: the caller skips V.42's ODP / ADP
                                   (start the V.42 endpoint without detection); calling: 0 */
    v90m_end   end;
} v90m_state;
void     v90m_get_state(const v90m_t *m, v90m_state *st);

/* which end began a rate renegotiation, a retrain or a cleardown */
typedef enum { V90M_SIDE_NONE = 0, V90M_SIDE_NEAR, V90M_SIDE_FAR } v90m_side;
/* ... and why. The far end's signals carry no reason: V90M_STOP_ASKED, its
 * cleardown too */
typedef enum {
    V90M_STOP_NONE = 0,
    V90M_STOP_ASKED,            /* near end: v90m_retrain */
    V90M_STOP_CLEARDOWN,        /* near end: v90m_cleardown */
    V90M_STOP_SNR_DECLINED,     /* near end: the rate needs a better signal than we receive */
    V90M_STOP_SNR_STEP,         /* near end: the same, fallen in a step (V90M_ECHO_RETRAIN, _SEARCH) */
    V90M_STOP_SNR_LOW,          /* near end: well below the call's best for long (V90M_ECHO_RETRAIN, _SEARCH) */
    V90M_STOP_NO_SIGNAL,        /* near end: nothing is being received */
    V90M_STOP_B1,               /* near end: a renegotiation's training failed (V90M_ECHO_RETRAIN, _SEARCH) */
    V90M_STOP_TIMEOUT,          /* near end: training did not complete in time */
    V90M_STOP_RATE_UP,          /* near end: the SNR allows a higher rate again (V90M_ECHO_RETRAIN, _SEARCH) */
    V90M_STOP_TX_SLIP           /* near end: what we send slipped on its way, so the far end's
                                   receiver is out of step with our frames (V90M_ECHO_SEARCH) */
} v90m_stop;

typedef struct {
    v90m_conn  modulation;
    int        tx_bps, rx_bps;
    int        snr_db10;        /* receiver signal to error, 0.1 dB, 0..600; -1 = none.
                                   While connected, the engine's figure, in a retrain too;
                                   where it has none, the last measured while data moved.
                                   After the end of the call, that last value; -1 only if
                                   none was measured this call. Until v90m_reset */
    int        rtd;             /* round-trip delay measured in the handshake, samples; -1 = none
                                   (answering: V.34, V.90, V.92, x2, K56flex; calling: V.32bis,
                                   V.34, V.90, V.92); live or kept as snr_db10 is */
    int        echo_delay;      /* answering V.90 / V.92 / x2 / K56flex: in use (configured
                                   or measured) by the engine running now, during a retrain
                                   or after the end the call's; samples; -1 = none, and
                                   always -1 calling */
    unsigned   retrains;        /* begun, this call */
    unsigned   renegotiations;  /* rate renegotiations that stopped the data, this call:
                                   counted when data moves again, when it becomes a retrain,
                                   or when the call ends in it (not a cleardown's stop, ours
                                   or the far end's) (answering: V.34, V.90, V.92, x2, K56flex; calling:
                                   V.32bis, V.34, V.90, V.92) */
    unsigned   reversals;       /* (appended) HST: channel reversals, this call; 0 otherwise */
    /* (appended) answering V.34, in data mode or a rate renegotiation: the echo
     * cancellers; all -1 otherwise. Each covers a 12 ms window of what we sent:
     * a delay is where its window starts and a peak the strongest tap in it,
     * samples; a loss is the echo path's as modelled, 0.1 dB (-1 while empty).
     * "far" cancels the echo a round trip later (-1 when not in use). An echo
     * whose delay moves out of its window is no longer cancelled: its model
     * fades (the loss rises) and the SNR falls. */
    int        ec_in_db10, ec_res_db10;    /* received power into the cancellers and left after
                                              them, 0.1 dB below full scale (32767 squared) */
    int        ec_near_delay, ec_near_peak, ec_near_loss_db10;
    int        ec_far_delay, ec_far_peak, ec_far_loss_db10;
    /* (appended) V.34, either role: which end last stopped the data, or began training
     * again (a renegotiation that became a retrain, a retrain's next attempt), and why;
     * both 0 before the first, and in other modulations */
    v90m_side  stop_by;
    v90m_stop  stop_why;
} v90m_stats;
void     v90m_get_stats(const v90m_t *m, v90m_stats *st);

/* Start-up diagnostics (added in 0.6.1): how far the call got, what it
 * chose, and why it ended, in either role, in one place; for a log line
 * such as "start-up failed (P2D_ERR_INFO1A, phase2, V.92)". Cheap; fine
 * to read after every sample, and kept after the end until v90m_reset. A
 * struct and a function of their own: v90m_state and v90m_stats keep their
 * size within 0.6, and so does v90m_diag from 0.6.1 on.
 *
 * The start-up failed if, and only if, the call ended (v90m_state.end is
 * not V90M_END_NONE) and data_reached is 0. A retrain that fails after
 * data mode (V90M_END_RETRAIN_FAILED in the retrain's Phase 2, 3 or 4) is
 * not a start-up failure: data_reached is 1. */
typedef enum {
    V90M_PHASE_NONE = 0,    /* before the first sample */
    V90M_PHASE_TONE,        /* answering: the silence and our answer tone (with
                               K56flex, V.8bis before them); calling: listening
                               for the answer tone */
    V90M_PHASE_V8,          /* V.8: CM, JM, CJ */
    V90M_PHASE_PHASE2,      /* V.34, V.90, V.92, x2, K56flex: Phase 2, a
                               retrain's too */
    V90M_PHASE_PHASE3,      /* ... Phase 3 */
    V90M_PHASE_PHASE4,      /* ... Phase 4 */
    V90M_PHASE_TRAIN,       /* V.21, V.22, V.22bis, V.32bis, Bell, which have no
                               phases: their start-up; also a caller without V.8
                               being waited for, and calling, the wait for a
                               pre-V.8 or Bell answerer's signal */
    V90M_PHASE_DATA         /* data mode, rate renegotiations included (and
                               V.22bis's and V.32bis's retrains) */
} v90m_phase;
typedef struct {
    int        error;       /* why the call ended, as the modem's engines say
                               it: v90m_err_name(error). 0 while the call goes
                               on, and after an orderly cleardown (ours or the
                               far end's) once data mode was reached. A start-up
                               that failed: the deepest cause with a name (an
                               engine's own such as P2D_ERR_INFO1A, or the
                               modem's own limit such as ANS_ERR_TIMEOUT). After
                               data mode: how the call was lost
                               (P34_ERR_CARRIER, ANS_ERR_RETRAINS, ...) */
    v90m_phase phase;       /* the furthest phase the call reached, in the
                               order of the enum: it never goes back (a
                               retrain's Phase 2 leaves it as it was) and is
                               kept after the end. A V.92 call whose training
                               failed in Phase 3, retrained and died in that
                               retrain's Phase 2 reads V90M_PHASE_PHASE3; its
                               error is the final cause (P2D_ERR_...) */
    v90m_conn  selected;    /* the modulation chosen: from V.8's JM, or for a
                               modem without V.8 once its signal is heard,
                               whether or not its training finishes;
                               V90M_CONN_NONE before. It then follows the call
                               to the modulation in force: V.92 once Phase 2
                               agrees PCM upstream, V.34 once a V.90 caller's
                               INFO1a selects it, x2 or K56flex at their point
                               of no return, the connection's once connected.
                               V.8's V.22 item (V.22 or V.22bis):
                               V90M_CONN_V22BIS until the connection says
                               which */
    int        data_reached;    /* 1 once data mode was reached this call (user
                                   data moved both ways: v90m_state.moving), kept
                                   after the end */
} v90m_diag;
void     v90m_get_diag(const v90m_t *m, v90m_diag *d);
/* The name of an error of v90m_diag ("P2D_ERR_INFO1A"), "none" for 0, "?"
 * for a number that is no error; never NULL. Diagnostic text, not an enum:
 * the numbers may change in any version, the names do not within 0.7.x
 * (the list: docs/api.md). */
const char *v90m_err_name(int code);
/* Short names for a log line, never NULL, "?" outside the enum; they do
 * not change within 0.7.x. Phases: "none", "tone", "v8", "phase2",
 * "phase3", "phase4", "train", "data". Modulations: "none", "V.21",
 * "V.22", "V.22bis", "V.90", "V.34", "V.32bis", "V.92", "Bell 103",
 * "Bell 212A", "x2", "K56flex", "HST". */
const char *v90m_phase_name(v90m_phase p);
const char *v90m_conn_name(v90m_conn c);

/* The V.34 transmit cap's status (added in 0.6.2; V90M_OPT_V34_TX_CAP):
 * answering, V.34 (and V.34 selected by a V.90 caller's INFO1a), our
 * transmit direction, from the last Phase 2 and Phase 4 of the call, kept
 * after the end until v90m_reset. All three are 0 when calling, on any
 * other call (x2 and K56flex included), and before V.34 training began. A
 * struct and a function of their own, as v90m_diag: v90m_stats keeps its
 * size within 0.6, and so does v90m_v34_cap from 0.6.2 on. Cheap; fine to
 * read after every sample. For the host's count: a caller whose ask_bps is
 * above its proj_bps and whose error control failed (docs/answering.md). */
typedef struct {
    int        proj_bps;    /* the caller's own projection for our transmit,
                               bit/s (2400 x INFO1c / INFO1a bits 30:33 at
                               the symbol rate in use); 0 = none */
    int        ask_bps;     /* the maximum the caller's MP asks of our
                               transmit, bit/s; 0 until its MP came; after
                               a cleardown (ours or the caller's), the one
                               data mode last began with */
    int        capped;      /* 1: V90M_OPT_V34_TX_CAP lowered our MP's offer
                               below what it would have been without it
                               (proj_bps below our ceiling); 0 otherwise, and
                               always without the option */
} v90m_v34_cap;
void     v90m_get_v34_cap(const v90m_t *m, v90m_v34_cap *c);

/* Who began the call's rate renegotiations and retrains, and why (added in
 * 0.7.1): of v90m_stats.renegotiations and retrains, the far end's and
 * ours, in either role and every modulation that has them; kept after the
 * end until v90m_reset. A struct and a function of their own, as
 * v90m_v34_cap: v90m_stats keeps its size within 0.7, and so does
 * v90m_restarts from 0.7.1 on. Cheap; fine to read after every sample.
 * reneg_ours + reneg_far is renegotiations and retrain_ours + retrain_far
 * is retrains (calling, after a V.22bis or V.32bis call has ended, when
 * v90m_stats.retrains reads 0, these still read the call's). A
 * renegotiation is the far end's when its signal stopped the data (its S,
 * its Rd or Ru; x2's and K56flex's clients, a V.32bis answerer's preamble:
 * always), else ours. A retrain is the far end's when its signal began it
 * (Tone A or Tone B, V.32bis's 1800 Hz or AC, V.22bis's S1, K56flex's
 * tone B, HST: the far end's 0x2R or 0x3R carried out with training, ours
 * granted or its own), else ours. V.22bis: calling only (answering, its
 * retrains are in neither count). The far end's and the host's counts stop
 * at 65535 (where the far end's would, the ours read too high). A
 * v90m_retrain that is accepted makes the next retrain counted the host's
 * when it is ours; any retrain counted after it settles it (a far end's
 * that came first took its place). */
typedef enum {
    V90M_CAUSE_NONE = 0,    /* none yet */
    V90M_CAUSE_FAR,         /* the far modem began it */
    V90M_CAUSE_OURS,        /* ours: a step of a start-up, retrain or renegotiation
                               failed or ran out of time, a failed V.92 start-up,
                               HST's training after MNP's agreement, its upshift,
                               the V.90 / V.92 caller's renegotiation back up
                               once the line is good again, or a modulation
                               that says no more */
    V90M_CAUSE_RX_ERRORS,   /* ours: our receiver's errors too many for the rate
                               (V.34's, V.90's and V.92's rate drop, as a
                               renegotiation or, with no lower rate, a retrain;
                               the V.90 / V.92 caller's watch on its receiver,
                               as a renegotiation down or a retrain;
                               V.32bis's; HST's frame errors) */
    V90M_CAUSE_RX_LOST,     /* ours: our receiver lost the far end's data or
                               signal (V.34's and V.90's dead receiver, HST's
                               receiver out of data or its carrier gone) */
    V90M_CAUSE_HOST         /* ours: v90m_retrain */
} v90m_cause;
typedef struct {
    unsigned   reneg_ours, reneg_far;       /* renegotiations, counted as
                                               v90m_stats.renegotiations is */
    unsigned   retrain_ours, retrain_far;   /* retrains begun */
    unsigned   retrain_host;                /* of retrain_ours, v90m_retrain's */
    v90m_cause last;            /* the cause of the one of them begun last (a
                                   renegotiation once it counts), _NONE before */
    int        last_retrain;    /* 1: that one is a retrain, 0: a renegotiation */
    unsigned   last_ms;         /* where it began (a renegotiation: where data
                                   stopped), ms from the first sample since
                                   v90m_create, v90m_init or v90m_reset (it wraps after
                                   2^32 samples, 6.2 days); 0 with _NONE */
} v90m_restarts;
void     v90m_get_restarts(const v90m_t *m, v90m_restarts *r);
/* "none", "far", "ours", "rx_errors", "rx_lost", "host"; "?" outside the
 * enum; never NULL, and they do not change within 0.7.x */
const char *v90m_cause_name(v90m_cause c);

/* K56flex's V.8bis exchange (added in 0.7.2): what our CL offered and what
 * the client's MS chose, answering with V90M_MOD_K56; settled when V.8bis
 * ends (some 2 to 4 s into the call), kept after the end until v90m_reset.
 * All 0 when calling, without V90M_MOD_K56, on an A-law line (no V.8bis)
 * and before V.8bis ended. A struct and a function of their own, as
 * v90m_restarts: v90m_stats keeps its size within 0.7, and so does
 * v90m_k56 from 0.7.2 on. Cheap; fine to read after every sample. For the
 * host's log: a client declined is one that would have run K56flex
 * version 1 (docs/answering.md, "K56flex versions"). A client whose MS
 * left the modulation to V.8 (no K56flex block) and got our ACK(1) reads
 * exchanged 0 here: v90m_qc.v8bis_ack says it (0.7.4). */
typedef struct {
    int        offered;     /* the versions our CL offered, a mask: bit 0
                               version 1, bit 1 version 2; 3 (both) by
                               default, 2 with V90M_OPT_K56_V2_ONLY; 0 when
                               no CL went out (no CRd from the caller) */
    int        exchanged;   /* 1: the client's MS selected K56flex (it
                               carried the K56flex block) */
    int        chosen;      /* the version that MS selected: its highest
                               version bit, 1 or 2 (3..5 for bits not yet
                               defined); 0 with no such MS, or none set */
    int        declined;    /* 1: we declined that choice (version 1 without
                               V90M_OPT_K56_V1: V.8bis NAK(3)); the call went
                               on as without K56flex */
    int        agreed;      /* 1: we acknowledged it (ACK(1)): K56flex's
                               Phase 2 follows (V90M_CONN_K56FLEX once the
                               client's INFO1c and our INFO1a agree) */
} v90m_k56;
void     v90m_get_k56(const v90m_t *m, v90m_k56 *k);

/* V.92 Quick Connect, answering (added in 0.7.4): the caller's QC1a heard
 * during our answer tone (V.92 8.2.1, Table 2) and what came of it: short
 * Phase 1 taken (QCA1d, QTS, ANSpcm; V90M_MOD_V92 offered, K56flex not
 * agreed, no V90M_OPT_NO_QC), the caller's TONEq or the fallback to V.8
 * (9.2.4.3), and short Phase 2 (9.4.1). Settled field by field as the call
 * goes, kept after the end until v90m_reset. All 0 when calling, and in a
 * call before a QC1a is heard (v8bis_ack apart: V.8bis comes first). A
 * struct and a function of their own, as v90m_k56: v90m_stats keeps its
 * size within 0.7, and so does v90m_qc from 0.7.4 on. Cheap; fine to read
 * after every sample. The QC1a reported is the first one heard in the
 * call, the one acted on: V.8 listens for no other (a QC1a sent again after
 * a fallback is not taken). */
typedef struct {
    int        heard;       /* 1: a QC1a during our ANSam (two equal copies) */
    int        uqts;        /* its UQTS (WXYZ) as a Ucode, 61..87; -1 for WXYZ
                               1111 (cleardown from modem-on-hold) or an octet
                               that is not an analogue modem's QC1a: ignored,
                               the call goes on with V.8; 0 when not heard */
    int        lapm;        /* its P bit (LAPM asked for); 0 when not heard */
    int        accepted;    /* 1: we answered it with QCA1d, QTS and ANSpcm */
    int        level_db10;  /* the ANSpcm level our QCA1d named (LM), 0.1 dBm0:
                               -95, -120, -150 or -180; 0 when not accepted */
    int        toneq_ms;    /* ms from the end of our QCA1d to the caller's
                               TONEq heard (within 2 s of it); 0 none */
    int        fallback;    /* 1: no TONEq within 2 s: our answer tone again
                               and V.8 (9.2.4.3) */
    int        bypass;      /* once heard, v90m_state.odp_bypass: V.42's ODP /
                               ADP skipped. Accepted without a fallback: both P
                               bits set (9.2.5); otherwise V.8's rule (V.92 at
                               both ends, LAPM in CM and JM: 9.3.1), so after a
                               fallback it can be 1. 0 when not heard */
    int        short_p2;    /* 0 not run; 1 short Phase 2 completed (9.4.1); 2
                               begun, then the full Phase 2 */
    int        v8bis_ack;   /* 1: with V90M_MOD_K56, the client's V.8bis MS
                               left the modulation to V.8 (no K56flex block)
                               and got our ACK(1) (V.8bis 9.7, 9.9.1), with or
                               without a QC1a after it */
} v90m_qc;
void     v90m_get_qc(const v90m_t *m, v90m_qc *q);

/* ------------------------------------- start-stop characters (V.14 basic)
 * Characters (1 start, 8 data LSB first, 1 stop, mark idle) on the bit pump
 * of a connected modem, without error control: pass v90m_async_getbit and
 * v90m_async_putbit as the modem's getbit / putbit with the object as user.
 * Fixed 512-octet queues each way; a character received with the receive
 * queue full is dropped, and not counted. */
typedef struct v90m_async v90m_async_t;
/* create / init: NULL on failure, *err as for v90m_create / v90m_init */
v90m_async_t *v90m_async_create(int *err);
size_t        v90m_async_mem_size(void);
v90m_async_t *v90m_async_init(void *mem, size_t len, int *err);
void          v90m_async_reset(v90m_async_t *a);
void          v90m_async_destroy(v90m_async_t *a);     /* NULL is fine */
int           v90m_async_getbit(void *a);
void          v90m_async_putbit(void *a, int bit);
size_t        v90m_async_write(v90m_async_t *a, const uint8_t *buf, size_t n);  /* octets accepted */
size_t        v90m_async_read(v90m_async_t *a, uint8_t *buf, size_t max);       /* octets delivered */
size_t        v90m_async_tx_pending(const v90m_async_t *a);   /* queued or being sent */
unsigned long v90m_async_frame_errors(const v90m_async_t *a);

/* -------------------------------------------- V.42 error control (LAPM)
 * One endpoint, on the bit pump of a connected modem: feed it the modem's
 * bits (v90m_ec_tx_bit from getbit, v90m_ec_rx_bit from putbit), tick it
 * every millisecond, and move user octets with write / read. With V.42bis or
 * V.44 compression when both ends agree; falls back to start-stop (no error
 * control) when the far end has no V.42 and fallback is on. */
typedef struct v90m_ec v90m_ec_t;

/* The ranges: a value outside them is V90M_EINVAL from create, init and
 * reset. Flags are 0 or 1. */
typedef struct {
    int originator;         /* 1 = the calling end, 0 = the answering end */
    int detect;             /* run the detection phase (V.42 7.2.1), 0..1 */
    int fallback;           /* when detection fails: 1 = start-stop, 0 = disconnect */
    int t400_ms;            /* detection phase timer, >= 0; 0 = the default, 750 */
    int establish_ms;       /* answerer: give up when no SABME comes this long after detection,
                               >= 0; 0 = never */
    int comp_policy;        /* V90M_COMP_AUTO / ALWAYS / NEVER (0..2) for our encoder */
    struct {
        int use_xid;            /* originator: negotiate with XID before SABME, 0..1 */
        int k_tx, k_rx;         /* window, 1..32 (k_tx), 1..127 (k_rx) */
        int n401_tx, n401_rx;   /* information field, octets, 1..256 */
        int fcs32;              /* 0..1 */
        int v42bis_tx, v42bis_rx;   /* V.42bis wanted, our send / receive direction, 0..1 */
        int v42bis_p1, v42bis_p2;   /* codewords 512..2048, string length 6..250 */
        int v44_tx, v44_rx;         /* V.44 wanted (preferred over V.42bis), 0..1 */
        int v44_p1_tx, v44_p1_rx;   /* codewords 256..2048 */
        int v44_p2_tx, v44_p2_rx;   /* string length 32..255 */
        int v44_p3_tx, v44_p3_rx;   /* history, octets 512..4096 */
        int t401_ms, t403_ms, n400; /* t401_ms >= 1; t403_ms >= 0, 0 = off; n400 >= 1 */
    } lapm;
    /* MNP (V.42 Annex A), answering: a caller's LR, in start-stop or HDLC,
     * leads to MNP; an ODP still leads to LAPM (protocol in the status) */
    struct {
        int enable;        /* 0..1, default 0: MNP off, the endpoint is 0.6.0's */
        int k;             /* 1..8, default 8 */
        int n401;          /* 1..256, default 64 (256 needs opt bit 0, value 1) */
        int opt;           /* parameter 8 bitmap, 0..3, default 2 (fixed-field LT/LA, no 256) */
        int framing;       /* highest framing mode we offer or accept, 2..3, default 3 */
        int t401_min_ms;   /* floor for the computed T401, 500..60000, default 1500 */
        int n400;          /* 1..255, default 12 */
    } mnp;
} v90m_ec_cfg;
#define V90M_COMP_AUTO   0
#define V90M_COMP_ALWAYS 1
#define V90M_COMP_NEVER  2

enum { V90M_EC_DETECT = 0, V90M_EC_ESTABLISH, V90M_EC_CONNECTED, V90M_EC_ASYNC,
       V90M_EC_RELEASING, V90M_EC_DISCONNECTED };
/* why an endpoint is V90M_EC_DISCONNECTED (v90m_ec_status.reason).
 * V90M_EC_R_N400 also ends a link that made no progress through n400
 * recoveries (docs/error-control.md "Bounded waits"; a busy peer, RNR,
 * is not counted). */
enum { V90M_EC_R_NONE = 0, V90M_EC_R_LOCAL, V90M_EC_R_PEER_DISC, V90M_EC_R_PEER_DM,
       V90M_EC_R_N400, V90M_EC_R_PROTOCOL, V90M_EC_R_NEGOTIATION,
       V90M_EC_R_NO_EC = 16, V90M_EC_R_COMPRESSION, V90M_EC_R_NO_SABME };
enum { V90M_EC_COMP_NONE = 0, V90M_EC_COMP_V42BIS, V90M_EC_COMP_V44 };
/* the protocol the answerer's detection chose (v90m_ec_status.protocol) */
enum { V90M_EC_PROTO_NONE = 0, V90M_EC_PROTO_LAPM, V90M_EC_PROTO_MNP, V90M_EC_PROTO_ASYNC };

typedef struct {
    int state, reason;
    int k_tx, k_rx, n401_tx, n401_rx;
    int comp_alg;                   /* V90M_EC_COMP_*, agreed */
    int comp_tx, comp_rx;           /* agreed, per direction */
    int enc_on, dec_on;             /* our encoder / decoder in use now */
    int alg_on;                     /* V90M_EC_COMP_* of the encoder / decoder in use */
    int comp_n2, comp_n7;
    int v44_n2_tx, v44_n7_tx, v44_n8_tx, v44_n2_rx, v44_n7_rx, v44_n8_rx;
    int fcs32;
    size_t tx_queued, rx_avail;
    int unacked;
    unsigned long rx_frames, rx_frames_bad;
    unsigned long tx_i, tx_i_retx, rx_i, rx_i_dropped;
    unsigned long tx_rej, rx_rej, t401_expiries, violations;
    unsigned long comp_in, comp_out, decomp_in, decomp_out;
    unsigned long async_overruns, async_framing;
    int protocol;                   /* V90M_EC_PROTO_* */
    int mnp_framing, mnp_opt, mnp_streamlined;  /* MNP: framing mode 2 or 3, parameter 8
                                                   agreed, the HST layout */
    int hst, hst_rates, hst_back300;            /* the HST profile agreed (an HST call whose
                                                   caller's 0xC0 has bit 0 and a rate in
                                                   common): 1, the rate mask (bit n:
                                                   2400n bit/s), 300 bit/s back channel */
    int attn_tx, attn_rx;           /* MNP: the type of the last LN sent, received */
    unsigned long rx_unknown;       /* MNP: valid frames of an unknown type */
    int rx_unknown_id;              /* MNP: the first octet of the last of them */
    int peer_ld_reason;             /* MNP: the reason in the far end's LD, 0 none */
    int peer_busy;                  /* (appended in 0.8.0) the far end cannot take our data
                                       now: LAPM's RNR, MNP's credit 0. Its T401 expiries are
                                       not a link in trouble (nor counted toward N400) */
} v90m_ec_status;

void        v90m_ec_cfg_default(v90m_ec_cfg *cfg, int originator);
/* create / init: NULL on failure, *err as for v90m_create / v90m_init
 * (V90M_EINVAL for a value outside the ranges above); reset: V90M_OK, or
 * V90M_EINVAL for e or cfg NULL or a value outside them, the endpoint left
 * as it was. An endpoint in memory of the caller's (v90m_ec_init): call
 * v90m_ec_destroy before that memory is freed or initialised again; it
 * frees nothing, but ends an HST link (v90m_ec_link_hst), without which
 * the modem keeps the endpoint's address */
v90m_ec_t  *v90m_ec_create(const v90m_ec_cfg *cfg, int *err);
size_t      v90m_ec_mem_size(void);
v90m_ec_t  *v90m_ec_init(void *mem, size_t len, const v90m_ec_cfg *cfg, int *err);
int         v90m_ec_reset(v90m_ec_t *e, const v90m_ec_cfg *cfg);
void        v90m_ec_destroy(v90m_ec_t *e);           /* NULL is fine */

int         v90m_ec_tx_bit(v90m_ec_t *e);               /* from the modem's getbit */
void        v90m_ec_rx_bit(v90m_ec_t *e, int bit);      /* from the modem's putbit */
void        v90m_ec_tick(v90m_ec_t *e, unsigned ms);    /* timers */
void        v90m_ec_line_stopped(v90m_ec_t *e);         /* on V90M_EV_DATA_STOPPED (moving 1 -> 0) */
void        v90m_ec_line_restored(v90m_ec_t *e);        /* on V90M_EV_DATA_MOVING (moving 0 -> 1) */
/* the line's rates, ours and the far end's (v90m_state.tx_bps, rx_bps), each
 * > 0: after v90m_ec_reset at V90M_EV_CONNECTED (a reset forgets them), and
 * at each V90M_EV_RATES.
 * MNP computes T401 and T404 from them (2400 until given); LAPM's timers are
 * the configured ones. V90M_OK, or V90M_EINVAL (e NULL, a rate <= 0) */
int         v90m_ec_set_rates(v90m_ec_t *e, int tx_bps, int rx_bps);
/* HST (V90M_MOD_HST): tie the endpoint to the answering modem m, before m
 * decides whether to offer HST (the end of ANSam): link before the first
 * sample. Linked, the endpoint follows m's decision: it holds T400 until m
 * has connected (or ended) on another path, and is then the unlinked
 * endpoint; on an HST call it takes the caller's bits from the start of
 * the line, so an LR sent during our training is kept. v90m_ec_reset keeps
 * the link (resetting at V90M_EV_CONNECTED is harmless). The link is
 * two-way, and either side ends it: v90m_destroy or v90m_reset of m;
 * v90m_ec_destroy, a reset with mnp.enable 0, or a link to another modem
 * of e; a second endpoint linked to m unlinks the first. So either may be
 * destroyed first, and e may serve a new modem per call: link again after
 * v90m_create or v90m_reset, before the first sample. Linking starts e's
 * call afresh, as v90m_ec_reset with its configuration does (the link is
 * for a call m has not decided yet), so linking again between calls
 * without a reset is enough. V90M_OK;
 * V90M_EINVAL for e or m NULL, e with mnp.enable 0 or an originator, or m
 * calling; V90M_ESTATE once m has decided. */
int         v90m_ec_link_hst(v90m_ec_t *e, v90m_t *m);

size_t      v90m_ec_write(v90m_ec_t *e, const uint8_t *data, size_t len);
size_t      v90m_ec_write_space(const v90m_ec_t *e);
size_t      v90m_ec_read(v90m_ec_t *e, uint8_t *data, size_t max);
size_t      v90m_ec_read_avail(const v90m_ec_t *e);
int         v90m_ec_tx_idle(const v90m_ec_t *e);        /* everything written was acknowledged */
int         v90m_ec_tx_busy(const v90m_ec_t *e);        /* a frame is still leaving the transmitter
                                                           (MNP: an LD owed too, either framing) */

void        v90m_ec_release(v90m_ec_t *e);              /* orderly: DISC, wait for UA; MNP: LD 255,
                                                           DISCONNECTED at once (wait for tx_busy 0) */
void        v90m_ec_abort(v90m_ec_t *e);                /* the line is gone: stop without a word, in
                                                           every state: V90M_EC_DISCONNECTED on return */
/* break signals (V.42 12.3.1): opt is one of these, len10ms the length in
 * 10 ms units. send_break: V90M_OK when the break is on its way;
 * V90M_EINVAL for any other opt; V90M_ESTATE when error control is not up
 * (V90M_EC_CONNECTED), a break of ours is still pending, or on an HST call
 * with its profile agreed (status hst 1: there, MNP's attention frames carry
 * the channel's attention codes, no break). get_break: 1 with *opt and *len10ms when a break came
 * (in its place among the octets read), else 0. */
#define V90M_BRK_NONDESTRUCTIVE_INSEQ      0x00
#define V90M_BRK_NONDESTRUCTIVE_EXPEDITED  0x40
#define V90M_BRK_DESTRUCTIVE_EXPEDITED     0xC0
int         v90m_ec_send_break(v90m_ec_t *e, int opt, int len10ms);
int         v90m_ec_get_break(v90m_ec_t *e, int *opt, int *len10ms);

int         v90m_ec_state(const v90m_ec_t *e);       /* V90M_EC_DETECT ... */
void        v90m_ec_get_status(const v90m_ec_t *e, v90m_ec_status *st);

#ifdef __cplusplus
}
#endif
#endif
