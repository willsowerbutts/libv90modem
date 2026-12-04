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
 * What a callback may do to the modem that calls it: v90m_retrain,
 * v90m_renegotiate, v90m_cleardown, v90m_get_state, v90m_get_stats, v90m_get_diag,
 * v90m_get_v34_cap, v90m_get_restarts, v90m_get_k56, v90m_get_qc,
 * v90m_get_data_end, v90m_get_negotiation, v90m_get_x2, v90m_get_status, v90m_get_phase2, v90m_get_mp_snr,
 * v90m_get_echo, v90m_get_decision, v90m_link_report (and anything on another object: every v90m_ec_* and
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
 * v90m_get_restarts, v90m_get_k56, v90m_get_qc, v90m_get_data_end,
 * v90m_get_negotiation, v90m_get_x2, v90m_get_status, v90m_get_phase2, v90m_get_echo and v90m_ec_get_status fill): with NULL a function returning int returns V90M_EINVAL, one
 * returning size_t or unsigned long 0, a void one does nothing; the three that
 * read as yes or no give the answer that ends a wait on them: v90m_ec_tx_idle
 * 1 (nothing is owed), v90m_ec_tx_busy and v90m_ec_get_break 0. A NULL buffer with a length above 0 is refused the same way:
 * v90m_process_* return V90M_EINVAL, the write and read functions 0 (nothing
 * moved), and v90m_ec_get_break with opt or len10ms NULL returns 0 and keeps
 * the break. Except the four called for every bit, v90m_ec_tx_bit,
 * v90m_ec_rx_bit, v90m_async_getbit and v90m_async_putbit: their object must
 * not be NULL. */
#ifndef V90MODEM_H
#define V90MODEM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define V90M_VERSION_MAJOR 0
#define V90M_VERSION_MINOR 8
#define V90M_VERSION_PATCH 2
/* "0.8.2": the version of the library linked in (may differ from the header) */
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
 * figure is one step of 1333 above it. From 0.8.0 the client's retrain
 * (its Tone A in data mode or in its rate change) is answered: a Phase 2
 * of x2's own (Tone B, reversals, our L1, its marker) and Phases 3 and 4
 * as at the start-up, data again some 8 s later; so is a rate change whose
 * B1 cannot be decoded, with a retrain of ours. Two retrains a call; one
 * more, or one that fails, ends it with V90M_END_RETRAIN_FAILED
 * (v90m_get_x2, v90m_get_restarts). */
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
/* Either role, not in the defaults: V.23 (ITU-T V.23, 1988), FSK with a
 * 1200 bit/s forward channel (1300 Hz mark, 2100 Hz space; 600 bit/s in
 * mode 1, 1300 / 1700 Hz) and a 75 bit/s backward channel (390 / 450 Hz),
 * start-stop characters as in V.21, no error control. By default the
 * videotex way (Prestel, Minitel): the answering end sends the forward
 * channel and receives the backward one, the calling end the other way
 * round; tx_bps and rx_bps say which. The options below turn it round,
 * make it half duplex, and choose mode 1. Chosen by V.8 (CM / JM offer
 * V.23); answering a caller without V.8: at once after the answer tone
 * when it is the only one of V.22, V.21 and V.23 offered, else only where
 * the others' waits have run out and the call would end (V.21 offered:
 * after its 20 s, some 28 s after the answer tone; V.22 alone: after its
 * 30 s): V.23 never shortens them. Calling, after ANS: the answerer's
 * forward mark (1300 Hz) for 300 ms. The calling end answers the
 * answering end's carrier once it has held mark 450 ms (circuit 109's 300
 * to 700 ms, Table 3/V.23), data 200 ms later (an answering end that
 * receives the forward channel needs 750 ms of it, over a V.25 calling
 * tone's burst); an answerer gives a caller 30 s (V90M_END_FAILED), a
 * caller an answerer 20 s; in data mode the far carrier gone 400 ms is
 * V90M_END_LOST. Half duplex: V90M_OPT_V23_HALF. Tried in simulation and
 * against this library only.
 * (0x0800 is also V90M_V8_V23HD below, by chance: that one is a bit of
 * V.8's menu in v90m_negotiation, V.23 half duplex, not a modulation flag;
 * V.23 duplex is V90M_V8_V23 there. The two words are never mixed.) */
#define V90M_MOD_V23      0x0800u
/* Bits 0-15 of .modulations are modulations (V90M_MOD_*); bits 16 and up
 * are options (V90M_OPT_*), never modulations. Since 0.8.0 the options
 * have a field of their own, v90m_cfg.options, where they are meant to go
 * (bits 16 and up of .modulations are nearly all taken); in 0.8 they are
 * still taken from .modulations too, for source compatibility, and the
 * two are joined (an option in either is on). An option added after 0.8
 * may be valid in .options only. */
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
/* Not a modulation (added in 0.8.0): an option bit, off by default.
 * Answering, with V90M_MOD_HST and an endpoint linked (v90m_ec_link_hst):
 * HST started through the V.42 XID, as a USR Courier calling a Courier
 * does it (docs/answering.md): on a V.22bis call at 2400 bit/s our LAPM
 * answers a caller's USR "HST" set in its XID with ours (and then offers
 * no compression), and the caller's DM switches the call to HST: our
 * V.22bis carrier off, 935 ms of silence, our HST forward channel at
 * 9600, the caller's back channel, MNP with no LR. A caller whose XID has
 * no such set, or that answers ours with SABME, gets LAPM as without it.
 * Without V90M_MOD_HST or a linked endpoint it changes nothing (like
 * V90M_OPT_K56_V1 without V90M_MOD_K56). Calling: ignored. */
#define V90M_OPT_HST_XID 0x80000u
/* Not a modulation (added in 0.7.4): an option bit, off by default.
 * Answering, with V90M_MOD_V92: a caller's V.92 Quick Connect request
 * (QC1a, V.92 8.2.1) is not taken; the call starts with V.8 as in 0.7.3,
 * whatever the caller sent before its CM. Without it Quick Connect is part
 * of V.92: a QC1a heard during our answer tone ends V.8 at once, short
 * Phase 1 (QCA1d, QTS, ANSpcm, the caller's TONEq) replaces the rest of
 * V.8, and a caller that does not complete it within 2 s gets our answer
 * tone again and V.8 (V.92 9.2.4). A safety valve per port, and what a
 * replay of a call answered by 0.7.3 or earlier needs (v90m-replay -Q).
 * Calling: ignored. */
#define V90M_OPT_NO_QC 0x100000u
/* An option: report V90M_EV_NEGOTIATION (v90m_get_negotiation). Off, the
 * event never comes; the report is kept either way. Both roles. */
#define V90M_OPT_NEG_EVENTS 0x200000u
/* (0.9.0) An option, in v90m_cfg.options only (in .modulations it is
 * V90M_EINVAL): report V90M_EV_DECISION (v90m_get_decision). Off, the
 * event never comes; the records are kept either way (poll them once a
 * block). Both roles. */
#define V90M_OPT_DECISION_EVENTS 0x2000u
/* Not a modulation (added in 0.8.0): an option bit, off by default.
 * Answering, with V90M_MOD_X2: our upstream lost in x2 data mode (the
 * check that would end the call V90M_END_LOST) starts a retrain of ours
 * (70 ms of silence, then Tone B; the client answers with its Tone A), as
 * the I-modem's server can. Off, the call ends as before: a retrain on our
 * account costs a working downstream, and the client retrains when its
 * own receiver fails. Counted in the same two a call as the client's.
 * Calling: ignored. */
#define V90M_OPT_X2_SERVER_RETRAIN 0x400000u
/* Not a modulation (added in 0.8.0): an option bit, off by default, and
 * EXPERIMENTAL. Answering, with V90M_MOD_X2 on an A-law line (alaw): x2 is
 * offered there too (spec X4, from the I-modem's firmware): our INFO0a
 * carries bit 21 as well, Phase 2 (and a retrain's exchange) is true
 * A-law, and every other octet we send is the mu-law-domain octet XOR
 * 0x2A (silence 0x55, our 0x7F XOR 0x2A; TRN 0x9B / 0x1B); the client decodes them back. No
 * real A-law x2 client is known; an A-law path with a mu-law gateway in it
 * cannot carry it (the call then ends V90M_END_X2_FAILED or
 * V90M_END_LOST). Without it x2 is not offered on an A-law line, as
 * before. Calling and mu-law: ignored. */
#define V90M_OPT_X2_ALAW 0x2000000u
/* Not a modulation (added in 0.8.0): an option bit, off by default.
 * Answering, with V90M_MOD_X2: our record lets the client send 31200
 * upstream (word 0 F37C, N 13, the I-modem's; spec X2) instead of 28800
 * (F33C, N 12, the default and 0.7.x's). A hardware Courier ran 31200 on
 * 10 of 10 calls for the spec's writer; the emulated Courier's rate change
 * fails at 31200 on every setting tried (docs/limits.md). max_up_bps below
 * 31200 lowers it again. Calling: ignored. */
#define V90M_OPT_X2_UP31200 0x8000000u
/* EXPERIMENTAL (0.8.0). Answering, with V90M_MOD_K56: K56flex's training
 * as real servers send it (spec K3; Gough Lui's server measured from its
 * recording): TRN1C 16416, Js repeated until the client's S is heard and
 * 0.3 s more, TRN2A 8320, TRN2B at least 4080, instead of SM56's TRN1C
 * 8448, Js 4 words, TRN2A 16336, TRN2B 2048. No S within 11 s of Js:
 * V90M_END_K56_FAILED. v90m_k56.profile says which ran. Off by default
 * until a hardware client has connected with it (docs/limits.md).
 * Calling: ignored. */
#define V90M_OPT_K56_REAL 0x800000u
/* EXPERIMENTAL (0.8.0). Answering, with V90M_OPT_K56_V1: a client whose MS
 * selected K56flex version 1 gets the training without TRN1B (R1, TRN1A,
 * TRN1C, Js; spec K6: a Lucent server left TRN1B out for a client that
 * asked by INFO1c alone). The data's grid of 24 then counts from TRN1C's
 * first symbol, our choice: no source says where such a client counts
 * from. For a live WebTV test only. Alone it changes nothing. Calling:
 * ignored. */
#define V90M_OPT_K56_V1_NO_TRN1B 0x1000000u
/* EXPERIMENTAL (0.8.0). Answering, with V90M_MOD_K56 on an A-law line
 * (alaw): K56flex is offered there too (V.8bis first, our CL's law octet
 * saying A-law), its Phase 2 in A-law (INFO1c 0x009, INFO1a 0x005) and its
 * training on A-law codes (spec K7; the levels a real A-law server sent,
 * measured from Gough Lui's recording: our mu-law indices, R its own), and
 * its data on A-law tables (MICA-firmware-derived data, owner's ruling:
 * our mu-law tables' indices as A-law codes, a data sign bit of 1 sent
 * negative), validated on that recording at 48000 / 0 dB. A pad of 3 or
 * 6 dB (no A-law training levels) ends it at the client's J24
 * (V90M_END_K56_FAILED, the engine's error K56D_ERR_LAW). For a test
 * number only. Without it an A-law line offers no K56flex. Calling:
 * ignored. */
#define V90M_OPT_K56_ALAW 0x4000000u
/* EXPERIMENTAL (0.8.0), with V90M_MOD_K56, either role: K56flex at 58000
 * and 60000 bit/s (rate codes 14 and 15) between two modems of this
 * library only. No client or server we know of has them; their tables
 * are of our own construction (docs/limits.md "Included tables
 * (K56flex)"), mu-law only, 60000 not behind a 3 dB pad. Answering: a
 * client's MP that asks code 14 or 15 is served it (without the option,
 * 56000, as before). Calling: our MP asks up to 60000 where the line and
 * our measure allow. NEVER set it on a line real clients call: it serves
 * private tables that no other modem has. */
#define V90M_OPT_K56_58_60 0x10000000u
/* Options (added in 0.8.0) for V90M_MOD_V23, off by default; without it
 * they change nothing. Either role.
 * V90M_OPT_V23_HALF: V.23 half duplex (V.250's "switched carrier"): the
 * forward channel both ways, one end at a time, turned round with
 * v90m_v23_rts and watched with v90m_v23_turn; offered in V.8 as V.23
 * half duplex (bit 11 of its modulation octets) in place of V.23 duplex.
 * V90M_OPT_V23_CALLER_FWD: the asymmetric call the other way round: the
 * calling end sends the 1200 bit/s forward channel and the answering end
 * the 75 bit/s backward one. V.8 has no way to say which end sends forward:
 * both ends must be set the same.
 * Mode 1 (the forward channel at 600 bit/s, 1300 / 1700 Hz) is chosen by
 * the rate ceiling of the forward channel's direction (max_down_bps when we
 * send it, max_up_bps when we receive it; half duplex the lower of the two)
 * at 1..1199; both ends must agree, as V.23 has nothing to agree it with. */
#define V90M_OPT_V23_HALF       0x20000000u
#define V90M_OPT_V23_CALLER_FWD 0x40000000u
/* Not a modulation (added in 0.8.0): an option bit, off by default. Either
 * role, V.34: no 3429 symbols a second, as before 0.8.0. From 0.8.0 V.34
 * offers 3429 (33600 bit/s) besides 2400, 3000 and 3200: our INFO0 says the
 * symbol rate is supported and that we may send it (V.34 Table 14 bits 14
 * and 19), and Phase 2 takes it wherever the far modem does the same and
 * the line probing favours it. With this bit our INFO0 says neither, and
 * the call goes as 0.7.x's did, sample for sample: for a host whose line
 * or far modem turns out to misbehave at 3429. From 0.9.0 V.90's and
 * V.92's V.34 upstream as well, either role: answering, our INFO0d says
 * the upstream may be at 3429 (V.90 Table 7 bit 40, with bits 14 and 19)
 * and INFO1d projects a rate for it to a caller whose INFO0a has bits 14
 * and 19; calling, our INFO0a has them, and INFO1a chooses 3429 when
 * INFO1d projects it the most (on a tie the higher symbol rate). With this
 * bit, neither end of that does: 3000 and 3200, as before 0.9.0 (but that
 * the answerer's INFO0d says 1664 points, bit 25, either way from 0.9.0,
 * and its INFO1d is the band model's). V.92's
 * PCM upstream has no symbol rate of this kind. Not x2's or K56flex's
 * upstream (3200 baud, which their clients are built for). Calling after
 * a K56flex agreement, our INFO0c stays without 3429 whatever this bit
 * says. Answering with x2 offered (from 0.8.2) or K56flex agreed, our
 * INFO0a does offer 3429 (without this bit): an x2 client sends its marker
 * and goes x2 as before, a client whose INFO1c takes K56flex up gets 3200
 * and the flagged INFO1a as before, and a caller that goes on as V.34 may
 * get 3429. */
#define V90M_OPT_V34_NO_3429    0x80000000u

/* the modulation of a connection (v90m_state.modulation) */
typedef enum {
    V90M_CONN_NONE = 0, V90M_CONN_V21, V90M_CONN_V22, V90M_CONN_V22BIS,
    V90M_CONN_V90, V90M_CONN_V34, V90M_CONN_V32BIS, V90M_CONN_V92,
    V90M_CONN_BELL103,          /* appended: the values above stay as they were */
    V90M_CONN_BELL212A,         /* V.22 at 1200 bit/s begun on the 2225 Hz Bell answer tone */
    V90M_CONN_X2,               /* (appended) x2: PCM downstream, V.34 upstream */
    V90M_CONN_K56FLEX,          /* (appended) K56flex: PCM downstream, V.34 upstream */
    V90M_CONN_HST,              /* (appended) HST: tx_bps the channel we send on, rx_bps the
                                   one we receive (they swap at a channel reversal) */
    V90M_CONN_V23               /* (appended) V.23: by default tx_bps 1200 answering, rx_bps 1200
                                   calling, 75 bit/s the other way (the modulation flag above) */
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
    V90M_EV_ENDED,              /* the modem stopped: see v90m_state.end */
    V90M_EV_NEGOTIATION,        /* (appended; only with V90M_OPT_NEG_EVENTS) before data
                                   mode is reached, something changed of what
                                   v90m_get_negotiation or v90m_get_diag (phase, selected)
                                   tell, or v90m_state.used_v8 */
    V90M_EV_DECISION            /* (appended, 0.9.0; only with V90M_OPT_DECISION_EVENTS) the
                                   modem decided something about the line (a renegotiation, a
                                   retrain, a rate, giving up, or not to): v90m_get_decision
                                   has the record. At the end of the block (v90m_process_*)
                                   the decision came in, one event a record: after the
                                   sample's own events (V90M_EV_DATA_STOPPED for a
                                   renegotiation it began comes before it) */
} v90m_event;
typedef void (*v90m_event_fn)(void *user, v90m_event ev);

#define V90M_TX_LEVEL_MAX 16384     /* v90m_cfg.tx_level: x 181/128 (the tones' peak) fits 16 bits */

typedef struct {
    v90m_role      role;
    unsigned       modulations;     /* V90M_MOD_*; default all but V.92, Bell, x2, K56flex, HST and V.23. Either role:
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
    v90m_getbit_fn getbit;
    v90m_putbit_fn putbit;
    v90m_event_fn  on_event;        /* may be NULL: poll v90m_get_state() instead */
    int            send_ci;         /* calling: send CI before the answer tone (V.8 7.1) */
    int            k56_shift;       /* EXPERIMENTAL (0.8.0). Answering K56flex: our first data symbol
                                       this many symbols past the grid of 24 the client counts
                                       (from TRN1B's first symbol), 0..23 (else V90M_EINVAL);
                                       default 0, the grid itself. For a live A/B with a client
                                       whose grid is found off ours (spec K2). Calling: unused */
    void          *user;            /* passed to getbit, putbit and on_event */
    uint32_t       options;         /* (appended in 0.8.0) V90M_OPT_*, the options' own field:
                                       joined with any in .modulations (still taken there
                                       in 0.8); a bit that is no V90M_OPT_* is V90M_EINVAL.
                                       Default 0 */
} v90m_cfg;

/* Memory for v90m_init() / v90m_ec_init() / v90m_async_init() as part of a
 * struct of the caller's (nothing allocated at all): upper bounds of
 * v90m_mem_size() and the others for this version, on every platform. They
 * change with the version; the init functions check the length given. */
#define V90M_MEM_SIZE        (108u * 1024u)
#define V90M_EC_MEM_SIZE     (56u * 1024u)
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
 * training answering it) (x2, K56flex: V90M_ESTATE); V.92, V.90 (and
 * V.34 after a V.90 Phase 2): V90M_ESTATE when three have run without a
 * minute of data mode between them; V.34: when four have run without data
 * mode between them. Calling: once connected in V.22bis at 2400 bit/s, V.32bis, V.34, V.90,
 * V.92. V90M_OK, or V90M_ESTATE (none of those, or one under way).
 * Calling V.90 / V.92: 70 ms of silence and Tone A, Phase 2 to data mode
 * again (some 7 to 11 s); also during a rate renegotiation; V90M_ESTATE when
 * one is under way or three have run without a minute of data mode between
 * them. Either role: a retrain that fails, or one more due past that limit
 * (the far end's, or one the receiver needs; never v90m_retrain's), ends
 * the call with V90M_END_RETRAIN_FAILED (the receiver's after a cleardown,
 * V.90 9.7 / V.92 9.11). */
int      v90m_retrain(v90m_t *m);
/* (0.9.0) Ask for a rate renegotiation at the limits as they are: some 0.5
 * s without data, where a retrain takes 8. It begins both ends' frames
 * again, as for a far receiver that has lost its place in ours and decodes
 * nothing right while it stays locked. V.34 (11.6) and V.32bis (8.1, up to
 * the highest rate both ends have), either role; answering V.90 (its V.34
 * upstream, 9.6.1.1) and V.92 (its PCM upstream); calling V.90 and V.92
 * (9.6.2.1, 9.8.2.1: the downstream designed anew on the line as it is) and
 * x2. Counted as v90m_get_restarts' V90M_CAUSE_HOST, unless the far end's
 * renegotiation began first. V90M_OK, or V90M_ESTATE (another modulation,
 * not in data mode, or one under way). */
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
/* V.23 half duplex (V90M_OPT_V23_HALF), once in data mode: request to send
 * (V.24's circuit 105), on 1 / off 0. On: once the line has been quiet
 * (nothing over the carrier detector's threshold) for the quiet wait, our
 * carrier comes up with 30 ms of mark, then getbit is called for each bit
 * until it goes off; drop it after the last stop bit has been taken
 * (getbit), as what is asked for after that is not sent. Off: 20 ms more
 * of mark (on again in them: the turn goes on), the carrier fades out over
 * 20 ms, and our receiver is held at mark for the clamp: 150 ms (V.23
 * 8.5 i), or echo_delay and 40 ms when echo_delay (taken as the round trip
 * to the far end) is longer. The quiet wait is the clamp calling, the
 * clamp, echo_delay and 50 ms answering (it defers). A call without V.8
 * that took half duplex as a fallback starts no turn of ours before the
 * far end has been heard. A turn that waits 10 s for a quiet line while
 * no far carrier is believed ends the call V90M_END_LOST (the far end's
 * own turn, however long, is waited out). Before the far end has been
 * heard (V.8 says so at once, else two characters in one carrier) the
 * call is not CONNECTED, and 60 s from the start of half duplex with the
 * far end never heard (whatever came and went) ends it (V90M_END_FAILED);
 * once heard, a quiet line never ends it.
 * V90M_OK; V90M_ESTATE when the
 * call is not (yet, or any more) a half-duplex V.23 one in data mode;
 * V90M_EINVAL for a NULL m. */
int      v90m_v23_rts(v90m_t *m, int on);
/* ... and where the turn is: V90M_V23_QUIET, V90M_V23_SENDING (our carrier
 * is up: its mark before or after the data, or the data), or
 * V90M_V23_RECEIVING (the far carrier is heard); V90M_ESTATE as for
 * v90m_v23_rts, V90M_EINVAL for a NULL m (both negative). */
enum { V90M_V23_QUIET = 0, V90M_V23_SENDING = 1, V90M_V23_RECEIVING = 2 };
int      v90m_v23_turn(const v90m_t *m);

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
                                   (see v90m_retrain; answering V.90 / V.92
                                   / V.34: after data mode only, a start-up
                                   that never reached it ends
                                   V90M_END_FAILED); answering x2 (0.8.0): a retrain,
                                   the client's or ours, failed, or a third was due
                                   (before 0.8.0: the client's Tone A, which x2 did
                                   not serve); answering HST,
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

typedef struct {
    v90m_conn  modulation;
    int        tx_bps, rx_bps;
    int        snr_db10;        /* receiver signal to error, 0.1 dB, 0..600; -1 = none.
                                   What the receiver measures now (data mode's decisions):
                                   not the figure the rate was chosen from, which is
                                   v90m_get_mp_snr's (0.8.0); a line gone bad, or a
                                   receiver out of step, reads low here.
                                   While connected, the engine's figure, in a retrain too;
                                   where it has none, the last measured while data moved.
                                   After the end of the call, that last value; -1 only if
                                   none was measured this call. Until v90m_reset */
    int        rtd;             /* round-trip delay measured in the handshake, samples; -1 = none
                                   (answering: V.34, V.90, V.92, x2, K56flex; calling: V.32bis,
                                   V.34, V.90, V.92); live or kept as snr_db10 is. From 0.8.0
                                   a retrain's Phase 2 that has not measured it leaves the
                                   last measured (it read 0) */
    int        echo_delay;      /* answering V.90 / V.92 / x2 / K56flex: in use (configured
                                   or measured) by the engine running now, during a retrain
                                   or after the end the call's; samples; -1 = none, and
                                   always -1 calling */
    unsigned   retrains;        /* begun, this call */
    unsigned   renegotiations;  /* rate renegotiations that stopped the data, this call:
                                   counted when data moves again, when it becomes a retrain,
                                   or when the call ends in it (not a cleardown's stop, ours
                                   or the far end's) (answering: V.34, V.90, V.92, x2, K56flex,
                                   V.32bis from 0.9.0; calling: V.32bis, V.34, V.90, V.92) */
    unsigned   reversals;       /* (appended) HST: channel reversals, this call; 0 otherwise */
} v90m_stats;
void     v90m_get_stats(const v90m_t *m, v90m_stats *st);
/* (0.8.0) Our receiver's signal to error as the start-up made our MP, the
 * figure our receive rate was first chosen from: 0.1 dB, 0..600; -1 = none.
 * Answering V.34 and V.90 (V.90: the upstream, measured at the end of the
 * start-up's TRN2d), calling V.34; -1 for the other modulations. Start-up
 * only: a rate renegotiation does not change it (its own measure only
 * lowers its ceiling). Through a retrain's Phase 2 it is the last
 * start-up's; from the retrain's Phase 3 -1 until that start-up's MP. Kept
 * after the end until v90m_reset. Cheap.
 * (v90m_stats keeps its size: a function of its own) */
int      v90m_get_mp_snr(const v90m_t *m);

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
    int        sd_phase48;      /* (0.8.0) answering V.90: where our first Sd left
                                   our port against the start of the caller's Ja
                                   at our port, modulo 48 samples (the lcm of an
                                   Agere's 16-sample transmit grid and the 6-symbol
                                   frame: its verdict on our TRN1d is a function
                                   of it). Ja's start as our receiver times the
                                   first Ja frame it decodes: Ja's own, or a whole
                                   DIL descriptor after it. 0..47 from Phase 3's
                                   Sd on (the last Phase 3's after a retrain), -1
                                   before and otherwise. For the host's log of
                                   the next FRITZ!Box / Agere call */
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
 * its Rd or Ru, V.32bis's preamble; x2's and K56flex's clients: always),
 * else ours. A retrain is the far end's when its signal began it
 * (Tone A or Tone B, V.32bis's 1800 Hz or AC, V.22bis's S1, K56flex's
 * tone B, an x2 client's Tone A, HST: the far end's 0x2R or 0x3R carried out with training, ours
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
                               the V.90 / V.92 caller's and (0.9.0) V.32bis's
                               renegotiation back up
                               once the line is good again, or a modulation
                               that says no more */
    V90M_CAUSE_RX_ERRORS,   /* ours: our receiver's errors too many for the rate
                               (V.34's, V.90's and V.92's rate drop, as a
                               renegotiation or, with no lower rate, a retrain;
                               the V.90 / V.92 caller's watch on its receiver,
                               as a renegotiation down or a retrain;
                               V.32bis's, from 0.9.0 a renegotiation down or, at
                               its lowest rate, a retrain; HST's frame errors) */
    V90M_CAUSE_RX_LOST,     /* ours: our receiver lost the far end's data or
                               signal (V.34's and V.90's dead receiver, HST's
                               receiver out of data or its carrier gone) */
    V90M_CAUSE_HOST,        /* ours: v90m_retrain, or (0.9.0) v90m_renegotiate */
    V90M_CAUSE_RX_FRAMES,   /* (added in 0.7.7) ours: our V.34 receiver found itself
                               out of step with the far end's data frames (V.34's
                               and V.90's upstream: the stream moved by whole
                               symbols, a late packet played late or a clock jerk
                               on a packet bearer): 0.7.7 retrained; from 0.8.0 a
                               renegotiation at the same rates (its B1 puts the
                               frames back), x2 retrains, K56flex ends. (Its name
                               "rx_frames" has nothing to do with V.42's frame
                               counter v90m_ec_status.rx_frames.) */
    V90M_CAUSE_B1,          /* (appended, 0.9.0; decision records only) a renegotiation's
                               or a start-up's B1 could not be decoded */
    V90M_CAUSE_RATE_UP      /* (appended, 0.9.0; decision records only) room for a higher
                               rate (v90m_get_restarts counts its renegotiation as "ours") */
} v90m_cause;
typedef struct {
    unsigned   reneg_ours, reneg_far;       /* renegotiations, counted as
                                               v90m_stats.renegotiations is */
    unsigned   retrain_ours, retrain_far;   /* retrains begun (V.22bis's
                                               when they complete: one
                                               that never does is in
                                               neither) */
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
/* "none", "far", "ours", "rx_errors", "rx_lost", "host", "rx_frames"
 * (0.7.7), "b1", "rate_up" (0.9.0); "?" outside the enum; never NULL, and
 * they do not change within 0.7.x */
const char *v90m_cause_name(v90m_cause c);

/* K56flex's V.8bis exchange (added in 0.7.2): what our CL offered and what
 * the client's MS chose, answering with V90M_MOD_K56; settled when V.8bis
 * ends (some 2 to 4 s into the call), kept after the end until v90m_reset.
 * All 0 without V90M_MOD_K56, on an A-law line without V90M_OPT_K56_ALAW
 * (no V.8bis) and before V.8bis ended. Calling (0.8.0): the same fields
 * from our side: offered our versions, chosen the version our MS
 * selected, declined a NAK to it, agreed its ACK(1); profile, law, trn1b
 * and js_words the training as we received it (docs/api.md). A struct and a function of their own, as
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
    /* (0.8.0, for the host's log of a live A/B; all 0 until K56flex's
     * start-up, after our flagged INFO1a, has run in this call) */
    int        profile;     /* its training: 0 SM56's, 1 a real server's
                               (V90M_OPT_K56_REAL) */
    int        law;         /* its downstream: 0 mu-law, 1 A-law */
    int        trn1b;       /* 1: TRN1B was sent */
    int        js_words;    /* J words (32 symbols) our Js carried: 4 with
                               SM56's profile; with the real one, until the
                               client's S was heard and 0.3 s more */
} v90m_k56;
void     v90m_get_k56(const v90m_t *m, v90m_k56 *k);

/* x2 (added in 0.8.0): answering, what the client took up and what came of
 * it; calling (our x2 client), the same fields from our side: marker the one
 * we sent, retrains_far the server's (its Tone B), rec_w0 / rec_w1 the
 * server's record as we received it, asked_index our latest MP's, up_bps
 * what we send, cap_ignored 0 (docs/api.md). Settled field by field as the
 * call goes, kept after the end until v90m_reset. All 0 without
 * V90M_MOD_X2, marker -1; with x2 offered and before the marker, offered 1
 * and the rest so. A struct and a function of their own, as v90m_k56; its
 * fields are those of 0.8.x, some filled by later steps of it (0 until
 * then). Cheap; fine to read after every sample. */
typedef struct {
    int        offered;     /* 1: x2 offered in this call (V90M_MOD_X2 with
                               V90M_MOD_V34, on a mu-law line, or on an A-law
                               line with V90M_OPT_X2_ALAW) */
    int        law;         /* 1: A-law x2 (V90M_OPT_X2_ALAW on an A-law line), once
                               the marker came; 0 otherwise */
    int        marker;      /* the client's start-up marker, its 7 bits (0x4d
                               from a Courier); -1 none */
    int        retrains_far;    /* retrains begun by the client's Tone A */
    int        retrains_ours;   /* ... by us: a rate change's B1 that could not
                                   be decoded, or V90M_OPT_X2_SERVER_RETRAIN */
    unsigned   rec_w0, rec_w1;  /* our record's words 0 and 1 (x2-facts.md
                                   "Records": F33C or, with V90M_OPT_X2_UP31200,
                                   F37C; 7FFF), once the marker came; else 0 */
    int        asked_index;     /* the rate index of the client's latest MP
                                   taken (1..15); 0 none */
    int        cap_ignored;     /* MPs taken that asked for more than max_down_bps:
                                   served all the same (our record's word 1 is no
                                   cap for a U.S. Robotics client) */
    int        up_bps;          /* the client's upstream, bit/s, as its latest MP
                                   taken set it (in data mode, the rate in use;
                                   in a retrain, the last one); 0 none */
} v90m_x2;
void     v90m_get_x2(const v90m_t *m, v90m_x2 *x);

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

/* How a call ended after data mode (added in 0.7.5): which of the modem's
 * checks ended it, and where, in data mode, in a rate renegotiation or in
 * a retrain, for the host's log ("lost: b1 in reneg_b1, the far end's
 * renegotiation, 2380 ms in, SNR 26.5 dB"). Answering V.34 (also when a
 * V.90 caller's INFO1a selected it), V.90 and, from 0.8.0, x2 (its rate
 * change is always the far end's, reneg_ms -1 past reneg_s: nothing of ours
 * goes before the client's MP; our_rx_bps 0; a retrain's exchange is its
 * Phase 2); calling V.34. Settled when
 * the call ends (v90m_state.end), kept until v90m_reset. All 0 (check
 * V90M_STOP_NONE, stage V90M_STAGE_NONE, the -1 fields -1) while the call
 * goes on, after a start-up that failed (v90m_diag says why), and for every
 * other modulation (V.92, K56flex, HST, the calling V.90 modem and the
 * rest). A struct and a function of their own, as v90m_qc: v90m_stats keeps
 * its size within 0.7, and so does v90m_data_end from 0.7.5 on. Cheap; fine
 * to read after every sample. */
typedef enum {
    V90M_STOP_NONE = 0,         /* no report (above) */
    V90M_STOP_SIGNAL,           /* our receiver's signal watch: the far signal out of its
                                   equaliser 12 dB or more under its nominal for half a
                                   second (P34_ERR_CARRIER, DX_ERR_CARRIER); answering V.90
                                   from 0.8.0 also: our renegotiation's Rd answered by no S,
                                   and the one retrain that follows failing in its Phase 2
                                   (stage V90M_STAGE_RENEG_MP: the caller gone, noise or a
                                   tone in its place) */
    V90M_STOP_B1,               /* the far end's B1 more than one bit in eight wrong, in a
                                   start-up's Phase 4 (in a renegotiation that is a retrain
                                   from 0.7.5 on) */
    V90M_STOP_RATE,             /* no data signalling rate in common, or one that cannot be
                                   set up */
    V90M_STOP_CLEARDOWN_FAR,    /* the far modem cleared down */
    V90M_STOP_CLEARDOWN_OURS,   /* v90m_cleardown */
    V90M_STOP_RETRAINS,         /* one more retrain was due past the limit (why it was due:
                                   v90m_restarts.last) */
    V90M_STOP_RETRAIN_FAILED,   /* a retrain's start-up failed (v90m_diag.error: how) */
    V90M_STOP_OTHER             /* another cause (v90m_diag.error) */
} v90m_stop;
typedef enum {
    V90M_STAGE_NONE = 0,        /* no report */
    V90M_STAGE_DATA,            /* data mode, no renegotiation under way */
    V90M_STAGE_RENEG_S,         /* a rate renegotiation: the far end's S heard, its S-bar not
                                   yet, nothing of ours sent */
    V90M_STAGE_RENEG_TRAIN,     /* ... our S, S-bar and TRN (V.34) or Rd, Rd-bar and TRN2d
                                   (V.90): before our MP */
    V90M_STAGE_RENEG_MP,        /* ... the exchange of MP and MP' (V.90: CP and CP', and the
                                   silence and Rt a CPs asks for) */
    V90M_STAGE_RENEG_B1,        /* ... E and B1: data had begun again in one direction or
                                   none (tx_again, rx_again) */
    V90M_STAGE_RETRAIN          /* a retrain (retrain_phase: which phase of it) */
} v90m_stage;
typedef struct {
    v90m_stop  check;           /* which check ended the call */
    v90m_stage stage;           /* where it fired */
    v90m_phase retrain_phase;   /* V90M_STAGE_RETRAIN: V90M_PHASE_PHASE2, _PHASE3 or _PHASE4
                                   (a retrain due past the limit: the stage it was due in,
                                   and V90M_PHASE_NONE here); otherwise V90M_PHASE_NONE */
    int        reneg_far;       /* a renegotiation's stage: 1 the far end began it, 0 we did;
                                   otherwise -1 */
    int        reneg_ms;        /* ... ms from our first signal of it (V.34: our S; V.90: our
                                   Rd) to the end; 0 in V90M_STAGE_RENEG_S; otherwise -1 */
    int        tx_again;        /* V90M_STAGE_RENEG_B1: 1 our transmitter was sending data
                                   again (our B1 out); otherwise 0 */
    int        rx_again;        /* ... 1 our receiver was (the far end's B1 had passed) */
    int        far_ask_bps;     /* a renegotiation's stage: the most the far end's MP (V.34)
                                   or CP (V.90) of it asked for our transmit, bit/s; 0 before
                                   one came, and otherwise */
    int        our_rx_bps;      /* ... the most our MP of it offered for our receive, bit/s;
                                   0 before it (V90M_STAGE_RENEG_S, _TRAIN), and otherwise */
    int        snr_db10;        /* our receiver's signal to error as the check fired, 0.1 dB,
                                   0..600; -1 in V90M_STAGE_RETRAIN and with no report */
    int        level_db10;      /* the far signal out of our receiver's equaliser against its
                                   nominal, 0.1 dB, as the check fired (the signal watch counts
                                   under -120); 0 in V90M_STAGE_RETRAIN and with no report */
    int        quiet_ms;        /* how long the signal watch had found it under that, ms */
} v90m_data_end;
void     v90m_get_data_end(const v90m_t *m, v90m_data_end *e);
/* Short names for a log line, never NULL, "?" outside the enum; they do
 * not change within 0.7.x. Checks: "none", "signal", "b1", "rate",
 * "cleardown_far", "cleardown_ours", "retrains", "retrain_failed",
 * "other". Stages: "none", "data", "reneg_s", "reneg_train", "reneg_mp",
 * "reneg_b1", "retrain". */
const char *v90m_stop_name(v90m_stop s);
const char *v90m_stage_name(v90m_stage s);

/* The negotiation (added in 0.8.0): what V.8 said, and which modulation the
 * start-up is on and why, a fallback that has heard nothing yet included,
 * where v90m_diag.selected stays V90M_CONN_NONE. Cheap, fine after every
 * sample or at each V90M_EV_NEGOTIATION. trying and basis follow the call as
 * v90m_diag.selected does and are kept after the end, until v90m_reset. */
typedef enum {
    V90M_BASIS_NONE = 0,    /* nothing yet (V.8 running, or a calling modem waiting
                               for a pre-V.8 answerer's signal) */
    V90M_BASIS_TRYING,      /* answering a caller without V.8: our fallback, nothing of
                               the caller heard on it */
    V90M_BASIS_HEARD,       /* the far modem's signal for it was heard: x2 and
                               K56flex too, which the client's own signals choose */
    V90M_BASIS_V8,          /* chosen by V.8's JM; told from the JM on, which can
                               be before v90m_state.used_v8 reads 1 */
    V90M_BASIS_QC           /* answering: V.92 Quick Connect, taken in V.8's place
                               (no CM or JM) */
} v90m_basis;
/* V.8's modulation modes, bit n = item n of Table 4/V.8 */
#define V90M_V8_V34     0x0002u
#define V90M_V8_V34HD   0x0004u
#define V90M_V8_V32     0x0008u     /* V.32bis / V.32 */
#define V90M_V8_V22     0x0010u     /* V.22bis / V.22 */
#define V90M_V8_V17     0x0020u
#define V90M_V8_V29     0x0040u
#define V90M_V8_V27TER  0x0080u
#define V90M_V8_V26TER  0x0100u
#define V90M_V8_V26BIS  0x0200u
#define V90M_V8_V23     0x0400u
#define V90M_V8_V23HD   0x0800u
#define V90M_V8_V21     0x1000u
/* ... and its PCM modem availability */
#define V90M_V8_PCM_ANALOG   1u     /* V.90 / V.92 analogue modem */
#define V90M_V8_PCM_DIGITAL  2u     /* V.90 / V.92 digital modem */
#define V90M_V8_PCM_V91      4u
typedef struct {
    int       far_menu;     /* the far modem's V.8 menu was received: answering its CM,
                               calling its JM. 0: the four below are 0 */
    unsigned  cm_modes;     /* V90M_V8_*: the calling modem's CM */
    unsigned  cm_pcm;       /* V90M_V8_PCM_* of the CM */
    unsigned  jm_modes;     /* ... and the answering modem's JM: what both offer */
    unsigned  jm_pcm;
    v90m_conn trying;       /* the modulation the start-up is on now; V.8's V.22 item and
                               a V.22 start-up read V90M_CONN_V22BIS until the connection
                               says which */
    v90m_basis basis;       /* why */
} v90m_negotiation;
void     v90m_get_negotiation(const v90m_t *m, v90m_negotiation *n);
/* "none", "trying", "heard", "v8", "qc"; never NULL, "?" outside the enum */
const char *v90m_basis_name(v90m_basis b);

/* ------------------------------------------------- the host's line events
 * (0.8.0; the jitter gap/slip API, its shape agreed with nsdiald's owner,
 * D-F5.) A host with a jitter buffer knows what the modem can only infer:
 * where it played fill, and where it inserted or dropped a frame. These
 * tell the modem. A position is a sample of the modem's own count of
 * received samples: every sample given to v90m_process_* since
 * v90m_create, v90m_init or v90m_reset counts one, the first is 0 (32
 * bits: it wraps after 6.2 days, and positions are taken modulo 2^32).
 * Each call is a report, not an order: what the receiver sees decides,
 * and a report that is wrong (an event that did not happen, or not where
 * it says) costs no more than the event would have (docs/line-interface.md,
 * "The host's line events"). Each returns V90M_OK (taken, and counted in
 * v90m_status.line); V90M_EINVAL (m NULL, or a value out of the ranges
 * below; checked first); or V90M_ESTATE (no user data moving: before data
 * mode, in a training, retrain or rate renegotiation, after the end;
 * nothing done, nothing counted). Safe from a callback: they only record. */
#define V90M_LINE_GAP_MAX  8000     /* samples a gap: 1 s */
#define V90M_LINE_SLIP_MAX 480      /* samples a slip: a 60 ms frame */
/* Samples first_sample .. first_sample + n - 1 are the host's fill (a lost
 * or late frame played as zeros or comfort noise in its own slot: the
 * count does not move). n 1..V90M_LINE_GAP_MAX; first_sample within 8000
 * samples of the count now, either way. Call it before giving the fill:
 * the samples already given are past. The V.90 and V.92 calling receiver
 * (the PCM downstream) takes the span as fill where its signal is 15 dB or
 * more under the data's level (alone it needs 18 dB) and holds its
 * adaptation and its error watches across it, as for a hole it finds
 * itself; a span where the signal is the data's level is not held. The
 * other receivers ride a fill out by themselves (docs/limits.md): the
 * report is counted. */
int      v90m_line_gap(v90m_t *m, uint32_t first_sample, uint32_t n);
/* The host's own whole slip of delta samples: delta > 0 inserted (the
 * stream later by delta from there), < 0 dropped (earlier by -delta: those
 * samples never reach the modem). at_sample: for an insertion the first
 * sample inserted, for a drop the first sample given after the dropped
 * ones; the call may come before or after those samples are given.
 * 1 <= |delta| <= V90M_LINE_SLIP_MAX; at_sample within 8000 samples of the
 * count now, either way. 0.8.0: V.34's receiver (either role) and V.90's
 * and V.92's V.34 upstream renegotiate at the same rates (their error
 * watch's resync) as soon as a run of bad symbols that follows at_sample
 * has lasted 400 ms, where the watch takes about a second; a run that
 * ends sooner (a burst of noise) or none brings nothing, so a report of a
 * slip that did not happen costs nothing, and reports never bring more
 * renegotiations than the line itself does (the error watch's rules and a
 * budget bound them). 0.9.0: the V.90 and V.92 calling PCM downstream
 * moves back in step at the report, no retrain: an insertion reported
 * before its samples are given is left out exactly, a drop's symbols are
 * lost; a report after the fact moves the receiver's symbol numbers and
 * decides again what it decided since (report at once: V.92 at 53333
 * retrained at some places on reports 60 ms late, V.90 on none up to
 * 100 ms in the tests). Its decisions check each shift and undo one that
 * was wrong (a shift of a multiple of 6 cannot be checked, and stands), and
 * a budget bounds reports. V90M_OK says the report was taken and counted,
 * not that the receiver acted on it: it refuses one with its budget spent,
 * one more ahead while one waits, out of decision directed operation, or
 * past 960 samples of shift not yet confirmed (two of the largest in one
 * hold),
 * and says so nowhere (docs/line-interface.md). The other receivers come back in step by
 * their own watches, as without the call (docs/limits.md: V.32bis and
 * V.22bis ride it out, x2's upstream retrains; K56flex: see
 * docs/line-interface.md); their slip hooks (line E9, E10) are not done. */
int      v90m_line_slip(v90m_t *m, int32_t delta, uint32_t at_sample);
/* Advice from a host that cannot tell exactly (an ATA's report of a step,
 * seconds late): a step of about approx_delta samples, signed as
 * v90m_line_slip's delta, near at_sample; approx_delta 0: the alignment
 * was lost there by an unknown amount (a jitter buffer's resync).
 * |approx_delta| <= V90M_LINE_SLIP_MAX; at_sample from 40000 samples (5 s)
 * before the count now to 8000 after it. 0.8.0: approx_delta 0 is taken
 * as v90m_line_slip is (from at_sample, or from now when that is past);
 * any other is counted only (by the time an ATA reports it, the error
 * watch or the frame watch has acted). */
int      v90m_line_hint(v90m_t *m, int32_t approx_delta, uint32_t at_sample);
/* the reports taken (V90M_OK) since v90m_create, v90m_init or v90m_reset */
typedef struct {
    unsigned   gaps_host;       /* v90m_line_gap */
    unsigned   slips_host;      /* v90m_line_slip */
    unsigned   hints;           /* v90m_line_hint */
} v90m_line_events;

/* ------------------------------------------- the link supervisor (0.9.0)
 * Stage 1 of the link supervisor (#23, #24): every decision the modem takes
 * about the line is recorded (V90M_EV_DECISION, v90m_get_decision): which
 * rule fired, what it did and why, and the line as measured then. Nothing
 * here changes what the modem does. */

/* The host's error-control counters (V.42 or MNP, the library's own
 * v90m_ec or another), for the decision records and, later, the
 * supervisor's judgement: a host that has them reports them once a block,
 * or when they change. Versioned by size as v90m_status is: give
 * sizeof(v90m_link_counts) as the program knows it (in size). The modem
 * keeps the last report; it acts on none of it. */
typedef struct {
    size_t   size;              /* the octets the program filled (sizeof as it knows it) */
    int      peer_busy;         /* the far end cannot take our data now (RNR, MNP's credit 0) */
    unsigned i_sent, i_again;   /* I frames (LTs) sent, and sent again */
    unsigned rej_sent, rej_got; /* REJs sent, received */
    unsigned bad;               /* frames received with a bad FCS */
    unsigned t401;              /* T401 expiries */
    int      reserved0;         /* 0: the struct ends on its alignment (v90m_echo's) */
} v90m_link_counts;
/* V90M_OK; V90M_EINVAL for NULL m or c, or c->size under sizeof(size_t)
 * (members past c->size read 0). Totals since the link came up. Safe from a
 * callback */
int      v90m_link_report(v90m_t *m, const v90m_link_counts *c);

/* the branch taken (v90m_decision.rule, v90m_rule_name): only ever
 * appended to, at the end */
typedef enum {
    V90M_RULE_NONE = 0,
    /* V.34's receiver, either role, and V.90's V.34 upstream */
    V90M_RULE_B1_OURS_STEP,     /* our renegotiation's B1 undecodable: a step under it */
    V90M_RULE_B1_FAR_RETRAIN,   /* the far end's renegotiation's (or our up-step's) B1: retrain */
    V90M_RULE_B1_FAIL,          /* a start-up's B1 undecodable: the call ends */
    V90M_RULE_DEAD,             /* nothing received: retrain */
    V90M_RULE_SLOW_FRAMES,      /* the error watch, the frames suspect: the same rates */
    V90M_RULE_RESYNC,           /* the error watch: a renegotiation at the same rates first */
    V90M_RULE_RESYNC_BYPASS,    /* ... again, where the rules drop, for a slip's run */
    V90M_RULE_RESYNC_F19,       /* ... again, for an unbroken run */
    V90M_RULE_DROP,             /* the error watch, the resyncs spent: a lower rate */
    V90M_RULE_LOST,             /* the signal gone: the call ends */
    V90M_RULE_FRAMES,           /* the frame watch: the same rates */
    V90M_RULE_HOST_SLIP,        /* the host's slip report and the run it brought: the resync */
    V90M_RULE_HOST_SLIP_BYPASS, /* ... where the rules drop */
    V90M_RULE_HOST_SLIP_REFUSED,/* ... refused (a relapse, or the budget spent) */
    V90M_RULE_UP_STEP,          /* the line good again: a higher rate */
    V90M_RULE_FAR_RESTORE,      /* the far end's renegotiation after a drop of ours: the old ceiling */
    V90M_RULE_UP_REFUSED,       /* an up-step our own measure turned down */
    /* the V.90 / V.92 caller's downstream watch */
    V90M_RULE_V90A_LEVEL, V90M_RULE_V90A_COLLAPSE, V90M_RULE_V90A_REGRACE, V90M_RULE_V90A_SPENT,
    V90M_RULE_V90A_NOISE, V90M_RULE_V90A_UP,
    /* V.32bis's policy */
    V90M_RULE_V32_DROP, V90M_RULE_V32_UP, V90M_RULE_V32_RETRAIN, V90M_RULE_V32_GIVE_UP,
    /* x2's server */
    V90M_RULE_X2_B1, V90M_RULE_X2_FRAMES, V90M_RULE_X2_LOST, V90M_RULE_X2_DEAF,
    /* V.22bis, calling */
    V90M_RULE_V22_NO_SYNC, V90M_RULE_V22_NO_ANSWER, V90M_RULE_V22_LOST,
    /* HST */
    V90M_RULE_HST_ASK
} v90m_rule;

/* what the decision did (v90m_decision.action), cheapest first */
typedef enum {
    V90M_ACT_NONE = 0,      /* nothing: a decision not to act (a request refused, an
                               up-step our own measure turned down) */
    V90M_ACT_COAST,         /* ride it out, adapting nothing (stage 3) */
    V90M_ACT_REPAIR,        /* mend the receiver in place (stage 3) */
    V90M_ACT_RENEG_SAME,    /* a rate renegotiation at the same rates (its B1 puts the
                               frames back) */
    V90M_ACT_RATE_DOWN,     /* a renegotiation to a lower rate */
    V90M_ACT_RETRAIN,
    V90M_ACT_RATE_UP,       /* a renegotiation to a higher rate (or a higher ceiling) */
    V90M_ACT_GIVE_UP        /* the call ends */
} v90m_action;
/* the evidence the line showed then (v90m_decision.evid) */
#define V90M_EVID_STEP       0x0001u    /* the receiver's mean error rose 6 dB within a second */
#define V90M_EVID_LEVEL      0x0002u    /* the signal's level moved 3 dB from the data mode's own */
#define V90M_EVID_COLLAPSE   0x0004u    /* the error 12 dB or more over the rate's limit */
#define V90M_EVID_DEAD       0x0008u    /* the error over -9 dB: nothing is being received */
#define V90M_EVID_LOST       0x0010u    /* the signal 12 dB or more under its nominal */
#define V90M_EVID_HOLE       0x0020u    /* the signal was gone (a bearer's fill) within a second */
#define V90M_EVID_HOST_GAP   0x0040u    /* the host reported fill (v90m_line_gap) within a second */
#define V90M_EVID_HOST_SLIP  0x0080u    /* ... a slip or a hint (v90m_line_slip, _hint) */
#define V90M_EVID_FRAMES     0x0100u    /* the decoder's frame watch suspected a slip */
#define V90M_EVID_B1_BAD     0x0200u    /* a B1 could not be decoded */
#define V90M_NA              (-32768)   /* a figure the modulation in force does not measure */

typedef struct {
    size_t      size;           /* octets filled (set by v90m_get_decision) */
    uint32_t    seq;            /* counts every decision this call from 1: a gap is records
                                   lost (more than four waiting, the oldest dropped) */
    uint32_t    ms;             /* data mode this call, ms, at the end of the block it came in */
    v90m_conn   modulation;
    v90m_cause  cause;
    v90m_action action;
    v90m_rule   rule;           /* the branch taken: v90m_rule_name ("resync", "drop", ...) */
    int         shadow;         /* 0: the modem acted (stage 1's records all); 1 (stage 2):
                                   what the supervisor would have done, nothing done */
    int         rx_bps, tx_bps; /* the rates in force as it was taken */
    int         rx_bps_to;      /* the receive rate (or ceiling) asked for; 0 the same or none */
    /* the line as measured then (the last 10 ms measurement), 0.1 dB, each
     * V90M_NA where the modulation in force does not measure it */
    int         snr_db10;       /* our receiver's signal to error now */
    int         avg_db10;       /* ... its mean (the one rate_down reads) */
    int         margin_db10;    /* the mean over where the rate in force is given up; < 0 failing */
    int         fit_bps;        /* the rate the mean supports, 3 dB in hand; V90M_NA none */
    int         step_db10;      /* the mean a second before less now */
    int         best_db10;      /* the call's best mean, from 20 s into each data mode */
    int         level_db10;     /* the signal against its nominal */
    int         below_best_s;   /* s in a row 6 dB or more under best with the rate failing */
    int         since_hole_ms;  /* since the signal was last gone; -1 none */
    unsigned    evid;           /* V90M_EVID_* */
    int         echo_move;      /* stage 2: the echo search's verdict, samples; 0 none */
    v90m_link_counts link;      /* the host's last v90m_link_report; link.size 0: none yet */
} v90m_decision;
/* The oldest record not yet read, taken off: returns the library's
 * sizeof(v90m_decision) (versioned by size as v90m_get_status: give
 * sizeof(v90m_decision) as the program knows it); V90M_ESTATE when none is
 * waiting, V90M_EINVAL for NULL m or d or a size under sizeof(size_t).
 * Four are kept; read them after each block (or at each V90M_EV_DECISION,
 * with V90M_OPT_DECISION_EVENTS).
 * v90m_reset clears them. Safe from a callback */
int      v90m_get_decision(v90m_t *m, v90m_decision *d, size_t size);
/* short names for a log line, never NULL, "?" outside the enum: "none",
 * "coast", "repair", "reneg_same", "rate_down", "retrain", "rate_up",
 * "give_up"; the rules' (docs/api.md has the list) */
const char *v90m_action_name(v90m_action a);
const char *v90m_rule_name(v90m_rule rule);

/* The echo cancellers (0.9.0, the link supervisor's stage 1, #23): where
 * each one has put the echo of what we send, and how much of it it takes
 * away. A VoIP jitter buffer that grows or shrinks moves the echo; once it
 * leaves its canceller's window it is no longer cancelled, its model fades
 * (the loss rises) and the SNR falls, with no lower rate to mend it. Cheap;
 * fine to read after every sample. Versioned by size as v90m_get_phase2 is:
 * give sizeof(v90m_echo) as the program knows it; the library fills
 * min(size, its own sizeof) octets, zeroes the rest of a larger size, sets
 * e->size to the octets filled and returns its own sizeof (later releases
 * append members at the end only, after reserved0); V90M_EINVAL for NULL m
 * or e or a size under sizeof(size_t). v90m_status.echo is the same, whole. */
typedef struct {
    size_t size;                /* octets filled (set by v90m_get_echo) */
    int valid;                  /* 1: the figures below are live: V.34 (either role) or the
                                   answering V.90 / V.92 modem's V.34 upstream, in data mode
                                   or a rate renegotiation. 0 otherwise, and every figure -1 */
    int in_db10, res_db10;      /* received power into the cancellers and left after them, 0.1 dB
                                   below full scale (32767 squared); -1 where not measured (V.90) */
    int near_delay;             /* samples from our sending to the start of the near canceller's
                                   window (12 ms long) */
    int near_peak;              /* its strongest tap within that window */
    int near_loss_db10;         /* the echo path's loss as modelled, 0.1 dB; -1 while the model
                                   is empty */
    int far_delay, far_peak, far_loss_db10;    /* the same for the far canceller (the echo a
                                   round trip later, V.34 only); -1 when there is none */
    int reserved0;              /* always 0: the struct ends on its alignment, so that a
                                   member appended later is never in padding a smaller
                                   build of the program did not read */
} v90m_echo;
int      v90m_get_echo(const v90m_t *m, v90m_echo *e, size_t size);

/* Every status above in one call (0.8.0, API-I1; owner D-F3). The members
 * are the structs the separate getters fill, field for field the same
 * values at the same moment; those getters stay (thin parts of this one:
 * source compatible with 0.7), and new programs should prefer this.
 * Versioned by size: give sizeof(v90m_status) as the program knows it; the
 * library fills min(size, its own sizeof) octets (the prefix a program
 * built against an older, smaller v90m_status knows; a larger size, from a
 * program built against a later release, gets the rest zeroed: members
 * this library does not know read 0), sets s->size to the octets filled
 * from the library's own struct, and returns its own
 * sizeof(v90m_status): a later release appends members at the end only
 * (and a member struct that grows later is appended again whole, never
 * grown in place), so a program built against 0.8 keeps working against a
 * later library. NULL m or s, or a size under sizeof(size_t): V90M_EINVAL,
 * nothing written. Safe from a callback, as each getter is; it costs the
 * ten getters together, so a host reads it once a block rather than once a
 * sample. */
typedef struct {
    size_t           size;          /* octets filled (set by v90m_get_status) */
    v90m_state       state;
    v90m_stats       stats;
    v90m_diag        diag;
    v90m_v34_cap     v34_cap;
    v90m_restarts    restarts;
    v90m_k56         k56;
    v90m_x2          x2;
    v90m_qc          qc;
    v90m_data_end    data_end;
    v90m_negotiation negotiation;
    v90m_line_events line;          /* the host's line events (v90m_line_gap ...) */
    /* appended only, from here on: the symbol rates (0.8.1), then the
     * echo cancellers (0.9.0), and anything later after them. */
    int              pad_080;       /* always 0. 0.8.0's struct ends here (line, at 348 on
                                       a 64-bit host, padded to its sizeof 352; 344 on
                                       32-bit): this takes that padding, so that every
                                       member after it starts at or past every 0.8.0
                                       library's sizeof. A program tells a library that
                                       knows a member by the return value: at least the
                                       member's offset plus its size */
    /* the data mode's symbols a second, in force or last reached (as
     * state.tx_bps; set at data mode, held through a retrain until data
     * mode is back): a V.34 direction 2400, 2743, 2800, 3000, 3200 or 3429
     * (V.34 Table 1; this modem uses 2400, 3000, 3200, 3429), a PCM
     * direction (V.90, V.92, x2 or K56flex) 8000; 0 before data mode and
     * in every other modulation (V.32bis, V.22bis, V.21, V.23, HST). tx is
     * what we send, rx what we receive: answering V.90, x2 or K56flex tx
     * 8000 and rx the caller's V.34 upstream, calling the other way round;
     * V.92 with PCM upstream 8000 both ways */
    int              tx_sym_rate;
    int              rx_sym_rate;
    v90m_echo        echo;          /* (0.9.0) v90m_get_echo */
} v90m_status;
int      v90m_get_status(const v90m_t *m, v90m_status *s, size_t size);

/* V.90 / V.92 Phase 2 as the answering modem saw it (0.9.0): what each end
 * said of itself (INFO0), what we projected for the caller's upstream
 * (INFO1d), what the caller chose from it (INFO1a), the probing's tilt,
 * and the rates the call came to. For a bench that needs to see why a
 * caller took the upstream symbol rate it took.
 *
 * Answering only, once a V.90 / V.92 Phase 2 (9.2 of V.90, 9.3 / 9.4 of
 * V.92) is done in this call, and until the next one begins (a retrain's
 * Phase 2: V90M_ESTATE while it runs, its own result after). Not V.34's
 * Phase 2 (a V.8 call that chose V.34: V90M_ESTATE), not the calling
 * side (V90M_ENOTSUP). Versioned by size as v90m_get_status is: give
 * sizeof(v90m_phase2_t) as the program knows it; the library fills
 * min(size, its own sizeof) octets, zeroes the rest of a larger size,
 * sets p->size to the octets filled and returns its own sizeof (later
 * releases append members at the end only). NULL m or p, or a size under
 * sizeof(size_t): V90M_EINVAL; V90M_ESTATE and V90M_ENOTSUP as above;
 * nothing written on any error. Safe from a callback. */
#define V90M_P2_V34 0       /* INFO1a of Table 11/V.90: V.34 both ways */
#define V90M_P2_V90 1       /* Table 10/V.90: PCM downstream, V.34 upstream */
#define V90M_P2_V92 2       /* Table 18/V.92: PCM both ways */
/* an INFO0 sequence: ours (INFO0d, Table 7/V.90, Table 15/V.92) or the
 * caller's (INFO0a, Table 8/V.90, Table 16/V.92) */
typedef struct {
    uint32_t bits;          /* the sequence's bits from 12 on, bit n at bit n - 12: INFO0d's
                               12..41, INFO0a's 12..28 (the caller's as parsed and coded
                               again: its bits 26 and 27 as V.92 defines them) */
    int32_t  sr2743;        /* bit 12: 2743 supported in V.34 mode */
    int32_t  sr2800;        /* bit 13: 2800 supported in V.34 mode */
    int32_t  sr3429;        /* bit 14: 3429 supported in V.34 mode */
    int32_t  allow3429;     /* bit 19: 0 says "transmission with a symbol rate of 3429 is
                               disallowed" */
    int32_t  max_sr_diff;   /* bits 21:23 */
    int32_t  c1664;         /* bit 25: up to 1664-point constellations */
    int32_t  v92;           /* V.92: INFO0d bit 27, INFO0a bit 26 */
    int32_t  up3429;        /* INFO0d bit 40: V.90 with an upstream at 3429 (0 in INFO0a,
                               which has no such bit) */
} v90m_info0;
/* INFO1d's entry for one symbol rate (Table 9/V.90) */
typedef struct {
    int32_t  max_rate;      /* projected maximum data rate, x 2400 bit/s; 0 "cannot be used" */
    int32_t  hi_carrier;    /* the high carrier (for 3429 under Table 17/V.92: not sent) */
    int32_t  preemph;       /* pre-emphasis filter index, 0..10 */
} v90m_p2_rate;
typedef struct {
    size_t       size;          /* octets filled (set by v90m_get_phase2) */
    int32_t      mode;          /* V90M_P2_*: what the caller's INFO1a selected */
    int32_t      short_p2;      /* 1: V.92's short Phase 2 (9.4/V.92) ran: no probing and no
                                   INFO1d (their members 0) */
    int32_t      info0_exchanged;   /* 1: this Phase 2 began with the INFO0 exchange. 0: a
                                   retrain's, which has none: ours is what it would have
                                   sent, the caller's holds only what the first one's kept
                                   (sr3429, allow3429, c1664, v92), the rest 0 */
    v90m_info0   ours;          /* INFO0d (bit 28, ack, as 0): made again at the call from
                                   what the modem has now (its configuration and V.92 state),
                                   which is what this Phase 2's INFO0d said; not a copy kept */
    v90m_info0   peer;          /* the caller's INFO0a */
    /* INFO1d as we sent it: [0..5] for 2400, 2743, 2800, 3000, 3200, 3429 */
    v90m_p2_rate info1d[6];
    int32_t      info1d_min_pwr_red;    /* bits 12:14, dB */
    int32_t      info1d_add_pwr_red;    /* bits 15:17, dB */
    int32_t      info1d_freq_off;       /* bits 79:88, 0.02 Hz; -512 not measured */
    int32_t      info1d_table17;        /* 1: in Table 17/V.92's form (both INFO0s said V.92):
                                           bit 70 is info1d_pcm_up, not 3429's carrier */
    int32_t      info1d_pcm_up;         /* Table 17 bit 70: PCM upstream on offer */
    /* the caller's INFO1a as received */
    int32_t      up_sr;         /* bits 34:36: the upstream's symbol rate, 0..5 (2400 ...
                                   3429), 6 PCM upstream (Table 18/V.92) */
    int32_t      up_sym_rate;   /* the same in symbols a second: 2400 ... 3429, or 8000 */
    int32_t      up_hi_carrier; /* the upstream's carrier, pre-emphasis filter and projected */
    int32_t      up_preemph;    /*  rate: INFO1d's entry for up_sr, which INFO1a takes (Table */
    int32_t      up_max_rate;   /*  10/V.90 bits 34:36); 0 for a PCM upstream */
    int32_t      down_sr;       /* bits 37:39: 0..5 in V.34 mode (Table 11), else 6 */
    int32_t      info1a_hi_carrier; /* Table 11 (V.34 mode) only, our transmitter's: bit 25, */
    int32_t      info1a_preemph;    /*  bits 26:29, bits 30:33 (0 otherwise; Table 19/V.92 */
    int32_t      info1a_max_rate;   /*  has the carrier in bit 33) */
    int32_t      info1a_md_len;     /* bits 18:24, x 35 ms */
    int32_t      info1a_uinfo;      /* Table 10 bits 25:31 (V.90 mode): the 2-point train's Ucode */
    int32_t      info1a_freq_off;   /* bits 40:49, 0.02 Hz (not in Table 18) */
    /* the probing (L1 / L2) we received */
    int32_t      probed;        /* 1: analysed (0: V.92's short Phase 2) */
    int32_t      tilt_valid;    /* 1: tilt_db10 is measured (both levels above 0) */
    int32_t      tilt_db10;     /* its 3750 Hz tone against the tones' mean level from 600
                                   to 3300 Hz, 0.1 dB: what INFO1d's 3429 gate reads */
    /* this library's build: the 3429 gate's threshold (P2D_3429_TILT_DB10,
     * 0.1 dB; INFO1d projects 3429 under 3000 / 3200 when tilt_db10 is
     * below it) and the bench's P2D_3429_FORCE (1: 3429 projected strictly
     * over every other rate whenever the caller allows it) */
    int32_t      build_tilt_db10;
    int32_t      build_force3429;
    /* the rates, live: as they stand at the call, not as Phase 2 left them
     * (a rate renegotiation moves them; 0 until data mode; V.90's MP and
     * CP, 0 in V.34 and V.92 modes) */
    int32_t      up_bps;        /* data mode's upstream, bit/s (v90m_state.rx_bps) */
    int32_t      down_bps;      /* data mode's downstream (v90m_state.tx_bps) */
    int32_t      mp_up_max_bps; /* our last MP: the upstream's ceiling (bits 24:27 x 2400) */
    uint32_t     mp_up_rates;   /* our last MP: upstream rates bits 36:48, bit 0 = 4800 */
    uint32_t     cp_up_rates;   /* the caller's last CP: its upstream rates, bits 36:48 */
    int32_t      cp_down_bps;   /* the caller's last CP: the downstream rate it asked */
    int32_t      reserved0;     /* always 0: the members above end 4 octets short of an
                                   8-octet boundary, so a 64-bit host's sizeof would hide
                                   the next member appended in its padding; with this, any
                                   member appended changes sizeof on every host */
} v90m_phase2_t;
int      v90m_get_phase2(const v90m_t *m, v90m_phase2_t *p, size_t size);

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
        int v44_p3_tx, v44_p3_rx;   /* history, octets 512..8192 (4096 before 0.8.0):
                                       what we offer, 4096 by default; a caller's
                                       offer is taken up to 8192 unless this is
                                       set below 4096 */
        int t401_ms, t403_ms, n400; /* t401_ms >= 1; t403_ms >= 0, 0 = off; n400 >= 1 */
    } lapm;
    /* MNP (V.42 Annex A), answering: a caller's LR, in start-stop or HDLC,
     * leads to MNP; an ODP still leads to LAPM (protocol in the status) */
    struct {
        int enable;        /* 0..1, default 0: MNP off, the endpoint is 0.6.0's */
        int k;             /* 1..8, default 8 */
        int n401;          /* 1..256, default 64 (256 needs opt bit 0, value 1;
                              opt bit 0 agreed gives 256 both ways, and n401
                              then only sets our LR's parameter 4) */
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
    int peer_busy;                  /* (0.9.0) the far end cannot take our data now: LAPM's RNR
                                       (8.4.7), MNP's credit 0. Its T401 expiries meanwhile are
                                       no sign of a line in trouble */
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
/* How this call's HST was agreed (0.8.0; v90m_ec_get_hst_info): via the
 * caller's LR (its 0xC0) or the V.42 XID (V90M_OPT_HST_XID: the USR "HST"
 * set), the caller's 0xC0 flags and rates and 0xF1 (their_), ours (our_),
 * and on the XID path what committed the call: the caller's DM, or its
 * carrier lost (the DM lost). An absent value is -1; on the LR path the
 * 0xF1 values are -1 and trigger V90M_HST_BY_NONE. Flags: bit 0 HST, bit 3
 * the back channel at 300; rates: bit n is 2400n bit/s. */
#define V90M_HST_VIA_NONE   0
#define V90M_HST_VIA_LR     1
#define V90M_HST_VIA_XID    2
#define V90M_HST_BY_NONE    0
#define V90M_HST_BY_DM      1
#define V90M_HST_BY_CARRIER 2
typedef struct {
    int via;                          /* V90M_HST_VIA_* */
    int their_flags, their_rates, their_f1;
    int our_flags, our_rates, our_f1;
    int trigger;                      /* V90M_HST_BY_* */
} v90m_hst_info;
/* At any time: a fresh endpoint, or a call not (yet) HST, gives via
 * V90M_HST_VIA_NONE with every value -1 and trigger V90M_HST_BY_NONE.
 * V90M_OK, or V90M_EINVAL for e or info NULL */
int         v90m_ec_get_hst_info(const v90m_ec_t *e, v90m_hst_info *info);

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
