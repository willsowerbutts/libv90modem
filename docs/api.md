# API reference

The authority is [`include/v90modem.h`](../include/v90modem.h): every
field and function is commented there with the roles it applies to and
its error returns. This page groups the same content by topic and adds
nothing the header does not say, except where it names another source.
The API is not stable before 1.0; any 0.x version may change it
(`CHANGELOG.md`).

Rules the library keeps: C99, fixed-point arithmetic in the signal path,
no memory allocation after `v90m_create()` / `v90m_ec_create()`, no global
state (any number of modems in one process, one thread per object at a
time). Callbacks (`getbit`, `putbit`, `on_event`) are only ever made from
inside `v90m_process_*()` on the calling thread.

What a callback may do to the modem that calls it: `v90m_retrain`, `v90m_renegotiate`,
`v90m_cleardown`, `v90m_get_state`, `v90m_get_stats`, `v90m_get_diag`,
`v90m_get_v34_cap`, `v90m_get_restarts`, `v90m_get_k56`, `v90m_get_qc`,
`v90m_get_data_end`, `v90m_get_negotiation`, `v90m_get_x2`, `v90m_get_status`, `v90m_get_phase2`, `v90m_get_mp_snr`, `v90m_get_echo`, `v90m_get_decision`, `v90m_link_report` (and anything on another object: every `v90m_ec_*` and `v90m_async_*` function).
`v90m_reset` returns `V90M_ESTATE` and changes nothing. `v90m_destroy`
takes effect at the end of the sample under way: no event after it, the
rest of the block is silence (linear 0, mu-law 0xFF, A-law 0xD5), the
modem is freed (when it came from `v90m_create`) and `v90m_process_*`
returns `V90M_OK`. After a `v90m_destroy` from `getbit` or `putbit` the
rest of that sample still calls `getbit` and `putbit` with the host's
`user` pointer: free the user object (a `v90m_ec_t`, a `v90m_async_t`)
only after `v90m_process_*` returns, and never from a callback of a modem
that goes on. `v90m_init` on the modem's own memory is not allowed.

NULL: every function checks the object it is given (and the struct that
`v90m_get_state`, `v90m_get_stats`, `v90m_get_diag`, `v90m_get_v34_cap`,
`v90m_get_restarts`, `v90m_get_k56`, `v90m_get_qc`, `v90m_get_data_end`,
`v90m_get_negotiation`, `v90m_get_x2`, `v90m_get_status`, `v90m_get_phase2`, `v90m_get_echo` and `v90m_ec_get_status` fill): with
NULL a function returning `int` returns `V90M_EINVAL`, one returning
`size_t` or `unsigned long` 0, a `void` one does nothing. Except the four
called for every bit, `v90m_ec_tx_bit`, `v90m_ec_rx_bit`,
`v90m_async_getbit` and `v90m_async_putbit`: their object must not be
NULL. The three that read as yes or no give for NULL the answer that ends
a wait on them: `v90m_ec_tx_idle` 1 (nothing is owed), `v90m_ec_tx_busy`
and `v90m_ec_get_break` 0 (up to 0.7.7 all three returned `V90M_EINVAL`,
-1, which is true in C). A NULL buffer with a
length above 0 is refused the same way: `v90m_process_*` return
`V90M_EINVAL`, `v90m_ec_write`, `v90m_ec_read`, `v90m_async_write` and
`v90m_async_read` return 0 and move nothing, and `v90m_ec_get_break` with
`opt` or `len10ms` NULL returns 0 and keeps the break for the next call.

## Version

| | |
|---|---|
| `V90M_VERSION_MAJOR`, `V90M_VERSION_MINOR`, `V90M_VERSION_PATCH` | the header's version: 0, 8, 2 |
| `const char *v90m_version(void)` | "0.8.2": the version of the library linked in (may differ from the header) |

## Error codes

Negative returns.

| | value | meaning |
|---|---|---|
| `V90M_OK` | 0 | |
| `V90M_EINVAL` | -1 | a NULL or misaligned argument, or a configuration value out of range |
| `V90M_ENOTSUP` | -2 | a combination not implemented in this version: V.92 without V.90; x2 or K56flex without V.34, or calling; answering Bell 212A without V.22; calling, no modulation the calling role has |
| `V90M_ENOMEM` | -3 | create could not allocate, or init was given too little memory |
| `V90M_ESTATE` | -4 | not possible in the present state of the call |

## Lifecycle

| | |
|---|---|
| `void v90m_cfg_default(v90m_cfg *cfg)` | answering, the default modulations, `tx_level` 3000, `echo_delay` -1, the rest 0 or NULL |
| `v90m_t *v90m_create(const v90m_cfg *cfg, int *err)` | one modem; the only allocation the library makes for it. NULL on failure with `*err` (`err` may be NULL): `V90M_EINVAL` (cfg NULL or a value out of range), `V90M_ENOTSUP`, `V90M_ENOMEM`; `V90M_OK` otherwise |
| `size_t v90m_mem_size(void)` | octets `v90m_init` needs |
| `v90m_t *v90m_init(void *mem, size_t len, const v90m_cfg *cfg, int *err)` | the modem in memory of the caller's, at least `v90m_mem_size()` octets, aligned for any type; nothing is allocated, and `v90m_destroy()` frees no memory but still ends the call and releases any linked HST endpoint. Errors as `v90m_create`, and `V90M_EINVAL` for mem NULL or misaligned, `V90M_ENOMEM` for len too small |
| `int v90m_reset(v90m_t *m, const v90m_cfg *cfg)` | back to the start of a new call (the line went off-hook), same memory, the role and everything else from cfg. `V90M_OK`; or `V90M_EINVAL` (m or cfg NULL, a value out of range), `V90M_ENOTSUP`, or `V90M_ESTATE` (from a callback of m's), the modem left as it was |
| `void v90m_destroy(v90m_t *m)` | NULL is fine; from a callback it takes effect at the end of the sample under way (above) |

Memory bounds for this version, on every platform (they change with the
version; the init functions check the length given):

| | |
|---|---|
| `V90M_MEM_SIZE` | 108 KiB, for `v90m_init` |
| `V90M_EC_MEM_SIZE` | 56 KiB, for `v90m_ec_init` |
| `V90M_ASYNC_MEM_SIZE` | 2048, for `v90m_async_init` |
| `v90m_align` | a union for the alignment: `union { v90m_align a; uint8_t b[V90M_MEM_SIZE]; } mem;` |

## Configuration: `v90m_cfg`

| field | |
|---|---|
| `role` | `V90M_ROLE_ANSWER` (0, the called modem) or `V90M_ROLE_ORIGINATE` (1, the calling modem) |
| `modulations` | `V90M_MOD_*`; default all but V.92, Bell, x2, K56flex and HST. Either role: at least one (0 gives `V90M_EINVAL`), and V.92 only with V.90 (else `V90M_ENOTSUP`); x2 and K56flex answering only and with V.34 (else `V90M_ENOTSUP`) |
| `alaw` | the codec's law: 0 mu-law, 1 A-law |
| `codec_linear_rx` | answering: 1 = the codec receives in 16-bit linear, with no G.711 quantiser on the receive path (V.92 then designs the upstream constellation without its share of the noise); 0 = the received samples went through G.711, also when handed over as linear values. Calling: unused |
| `tx_level` | transmit RMS outside PCM modes, 16-bit units, 0 .. `V90M_TX_LEVEL_MAX` (16384; else `V90M_EINVAL`); default 3000. Near the top the peaks of V.34-family signals clip: a calling V.90 modem's V.34 upstream at 15360 or 16384 goes over full scale some tens of samples a call, and whether its B1 then gets through depends on the upstream rate the answerer picks. Back to back at 16384 (mu-law) the answerer picked 26400 and B1 failed up to 0.5.0; since 0.6.0's start-up it picks 24000 and the call connects. That is luck of the measurement, not headroom: 15360 is the level tested to connect |
| `max_tx_code` | answering, V.90 / V.92: the most downstream power the caller may ask for, -0.5 dBm0 less 0.5 dB per step, 1..31; 0 = 23 (-12 dBm0). Calling: unused (0..31 accepted) |
| `max_down_bps`, `max_up_bps` | rate ceilings, bit/s, >= 0; 0 = none. `max_down` caps what we send, `max_up` what we receive (named from the answering, server side), in V.34, V.90 and V.92, either role: V.92's PCM upstream (up to 48000) under `max_up` answering, `max_down` calling; 33600 holds it at 33333. V.32bis (either role): one rate both ways, under the lower of the two. V.21, V.22, V.22bis, Bell: unused. With x2 or K56flex, `max_up` 1..2399 is `V90M_EINVAL` (their V.34 upstream starts at 2400). HST (answering): `max_down` 1..4799 (under its lowest rate) and HST is not offered, the modem answers as without `V90M_MOD_HST`; from 4800 the call still opens at 9600, and from the retrain after MNP's LRs our forward rate is the best agreed one under `max_down`; the far end's forward channel (after a reversal) is held under `max_up`, at least 4800. A plain MNP agreement (the caller's LR with no HST rate in common) has no retrain: it stays at 9600 for the call |
| `echo_delay` | samples from a sample leaving to its echo starting back (the driver's buffering), >= 0; -1 = measure it in every start-up. Give at most the true one-way buffering: a large over-estimate can make answering V.34 fail (300 samples did in the audit reproducer), while answering V.90 / V.92 / x2 / K56flex clamps it to 1919. Calling V.90 / V.92: -1 measured in Phase 3 as answering measures it (0.8.0; before, -1 was taken as 0), a given value clamped to 1919 (over 202 samples Phase 2's reversals go out late by the difference; see [limits.md](limits.md)); see [line-interface.md](line-interface.md) |
| `getbit` | `int (*)(void *user)`: the next bit to send, 0 or 1 |
| `putbit` | `void (*)(void *user, int bit)`: a bit received |
| `on_event` | `void (*)(void *user, v90m_event ev)`; may be NULL: poll `v90m_get_state()` instead |
| `send_ci` | calling: send CI before the answer tone (V.8 7.1) |
| `user` | passed to `getbit`, `putbit` and `on_event` |
| `k56_shift` | (added in 0.8.0, **experimental**) answering K56flex: our first data symbol this many symbols past the grid of 24 the client counts (from TRN1B's first symbol), 0..23 (else `V90M_EINVAL`, either role); default 0, the grid itself. For a live A/B with a client whose grid is found off ours; the first value to try is 12 (Gough Lui's real server starts its data there, k56-facts.md "The grid from R2"). Calling: unused |
| `options` | (added in 0.8.0) the `V90M_OPT_*` bits in a field of their own: see "Options" below. Default 0; a bit that is no `V90M_OPT_*` is `V90M_EINVAL` |

0.8.0 adds `k56_shift` after `send_ci`, not at the end: there it fills a
hole on 64-bit hosts (before `options` was appended, `v90m_cfg` stayed 80
octets and `v90m_mem_size()` unchanged); at the end it would have moved
both. On 32-bit hosts the struct grew 56 -> 60 with it. `user` and the fields after `send_ci` move: rebuild
against the new header (the SONAME changes with 0.8.0).

### Options: `v90m_cfg.options` (0.8.0)

The `V90M_OPT_*` values below are options, not modulations. Up to 0.7
they could only be given in bits 16 and up of `modulations`, and 0.8.0
fills nearly every one of those bits. From 0.8.0 they have their own
field, `options` (`uint32_t`, appended to `v90m_cfg`), with the same
values. The rule:

- New code puts options in `options`, modulations in `modulations`.
- In 0.8 an option is still taken from `modulations` too (0.7 programs
  build and behave unchanged); the two are joined, so an option set in
  either is on.
- `options` takes only `V90M_OPT_*` bits; any other bit (a `V90M_MOD_*`
  among them) is `V90M_EINVAL`.
- An option added after 0.8 may be valid in `options` only; taking them
  from `modulations` may end in a later release.

`v90m_cfg` grows by this field (x86-64 80 -> 88 octets, 32-bit 60 -> 64; over 0.7.7, with `k56_shift`,
80 -> 88 and 56 -> 64; `.so.0.8` is a new SONAME anyway); every other field keeps its offset.

### Modulations: `V90M_MOD_*`

| | value | |
|---|---|---|
| `V90M_MOD_V21` | 0x0001 | |
| `V90M_MOD_V22` | 0x0002 | V.22 and V.22bis |
| `V90M_MOD_V32BIS` | 0x0004 | V.32bis and V.32 (both roles) |
| `V90M_MOD_V34` | 0x0008 | both roles |
| `V90M_MOD_V90` | 0x0010 | answering: the digital (server) side; calling: the analogue (client) side |
| `V90M_MOD_V92` | 0x0020 | with `V90M_MOD_V90` (alone: `V90M_ENOTSUP`): PCM upstream on offer (answering), or asked for (calling); not in the defaults |
| `V90M_MOD_BELL103` | 0x0040 | not in the defaults, either role |
| `V90M_MOD_BELL212A` | 0x0080 | not in the defaults, either role; answering only with `V90M_MOD_V22` (without: `V90M_ENOTSUP`) |
| `V90M_MOD_X2` | 0x0100 | with `V90M_MOD_V34` (without: `V90M_ENOTSUP`), not in the defaults. Answering: x2 as its server, offered on a mu-law line to a caller whose CM offers V.34 and no PCM; see [answering.md](answering.md), "x2". Calling (0.8.0; before, `V90M_ENOTSUP`): x2's client, our own answerer's test peer, on a digital path; see [calling.md](calling.md), "x2 and K56flex" |
| `V90M_MOD_K56` | 0x0200 | with `V90M_MOD_V34` (without: `V90M_ENOTSUP`), not in the defaults. Calling (0.8.0; before, `V90M_ENOTSUP`): K56flex's client, V.8bis as the responding station, our own answerer's test peer, on a digital path; see [calling.md](calling.md), "x2 and K56flex". Answering, experimental: K56flex as its server, offered on a mu-law line in V.8bis before V.8 (every caller then hears our answer tone later: 1.790 s without V.8bis, 3.807 s for a V.8bis caller without K56flex, 3.413 s for a K56flex client, as measured with 0.7.1's CL; 0.7.2's adds 3 to 4 ms to the last two, and a client declined for version 1 hears it 3.420 s later; from 0.7.4 a V.8bis caller whose MS has no K56flex block, leaves the modulation to V.8 and asks for ACK(1) gets it and hears it about 3.46 s later); see [answering.md](answering.md), "K56flex" |
| `V90M_MOD_HST` | 0x0400 | answering only (calling: `V90M_ENOTSUP`), needs no other bit, not in the defaults: HST, U.S. Robotics' asymmetric modem (a fast forward channel and a 450 or 300 bit/s back channel, MNP error control), as its answering side. Offered only when an MNP endpoint is linked with `v90m_ec_link_hst` before the modem decides (the end of ANSam), and `max_down_bps` is 0 or 4800 and up. A caller that sends neither CM nor AA is listened to for its back channel for 650 ms after ANSam (up to 2 s while 250-500 Hz energy is there): heard, HST (`V90M_CONN_HST`); not heard, V.22bis or V.21 as without HST, that much later. Callers that send CM or AA are answered exactly as without HST. No MNP link within 15 s: `V90M_END_HST_FAILED`. See [error-control.md](error-control.md) for the host's side |
| `V90M_MOD_V23` | 0x0800 | either role, not in the defaults: V.23 FSK, a 1200 bit/s forward channel (1300 / 2100 Hz; 600 bit/s, 1300 / 1700 Hz, in mode 1) and a 75 bit/s backward channel (390 / 450 Hz), start-stop as V.21, no error control; by default the answering end sends forward (videotex); see "V.23" below, [answering.md](answering.md) and [calling.md](calling.md). (Not to be read as `V90M_V8_V23HD`, also 0x0800: that is a bit of V.8's menu in `v90m_negotiation`, a different word) |
| `V90M_OPT_V34_TX_CAP` | 0x10000 | not a modulation (alone: `V90M_EINVAL`; bits 16 and up are options); off by default. Answering, V.34: cap our V.34 transmit at the caller's own INFO1c / INFO1a projection (our MP offers the lower of `max_down_bps` and the projection); for a host to set per call, see [answering.md](answering.md), "The V.34 transmit cap"; calling: ignored |
| `V90M_OPT_K56_V2_ONLY` | 0x20000 | an option (added in 0.7.2), off by default. Answering, with `V90M_MOD_K56`: our V.8bis CL offers K56flex version 2 alone (version octet 0x42) instead of versions 1 and 2 (0x43, the default from 0.7.2 on), and every K56flex selection is acknowledged: 0.7.1's exchange, for a replay of a call 0.7.1 answered or a client that dislikes 0x43; `V90M_OPT_K56_V1` then changes nothing; see [answering.md](answering.md), "K56flex versions"; calling: ignored |
| `V90M_OPT_NO_QC` | 0x100000 | an option (added in 0.7.4), off by default. Answering, with `V90M_MOD_V92`: a caller's V.92 Quick Connect request (QC1a) is not taken, and the call starts with V.8 as in 0.7.3. Without it Quick Connect is part of V.92: a QC1a heard during our answer tone is answered with short Phase 1 (QCA1d, QTS, ANSpcm), and a caller that does not finish it within 2 s gets the answer tone again and V.8. A safety valve per port, and what a replay of a call answered by 0.7.3 or earlier needs (`v90m-replay -Q`); calling: ignored |
| `V90M_OPT_HST_XID` | 0x80000 | an option (added in 0.8.0), off by default. Answering, with `V90M_MOD_HST` and an endpoint linked (`v90m_ec_link_hst`): HST started through the V.42 XID, as a U.S. Robotics Courier calling a Courier does it. On a V.22bis call at 2400 bit/s our LAPM answers a caller's USR "HST" set in its XID with ours (and offers no compression in that response), and the caller's DM switches the call to HST: our V.22bis carrier off, 935 ms of silence (`HST_XID_GAP_MS`), our forward channel at 9600 with the Courier's short training, the caller's back channel, MNP with no LR; `DATA_STOPPED` at the switch, then `RATES` and `DATA_MOVING`, no second `CONNECTED`. A caller whose XID has no such set, or that answers ours with SABME, gets LAPM as without it. Without `V90M_MOD_HST` or a linked endpoint it changes nothing; `v90m_ec_get_hst_info` tells how HST was agreed; see [answering.md](answering.md), "HST"; calling: ignored |
| `V90M_OPT_K56_V1` | 0x40000 | an option (added in 0.7.2), off by default, **experimental**. Answering, with `V90M_MOD_K56`: a client that selects K56flex version 1 is acknowledged and our (version 2) start-up runs; it may fail in training, past the point where V.34 could still be had (`V90M_END_K56_FAILED`). Without it such a client is declined (NAK(3)) and goes on to V.8 as without K56flex. For a test number; see [answering.md](answering.md), "K56flex versions". Calling (0.8.0): our MS offers versions 1 and 2 (else 2 alone) |
| `V90M_OPT_NEG_EVENTS` | 0x200000 | an option (added in 0.8.0), off by default, either role: report `V90M_EV_NEGOTIATION`, see "The negotiation" |
| `V90M_OPT_DECISION_EVENTS` | 0x2000 | (added in 0.9.0) in `.options` only (in `.modulations`, where bits 0 to 15 are the modulations', `V90M_EINVAL`), off by default, either role: report `V90M_EV_DECISION`, see "The link supervisor's decision records". Off, the event never comes; the records are kept either way |
| `V90M_OPT_K56_REAL` | 0x800000 | an option (added in 0.8.0), off by default, **experimental**. Answering, with `V90M_MOD_K56`: K56flex's training with a real server's lengths (Gough Lui's server, measured: TRN1C 16416, Js until the client's S is heard and 0.3 s more, TRN2A 8320, TRN2B at least 4080) instead of SM56's; no S within 11 s of Js: `V90M_END_K56_FAILED`. `v90m_k56.profile` says which ran; calling: ignored |
| `V90M_OPT_K56_V1_NO_TRN1B` | 0x1000000 | an option (added in 0.8.0), off by default, **experimental**. Answering, with `V90M_OPT_K56_V1`: a client whose MS selected version 1 gets the training without TRN1B, the grid of 24 then counted from TRN1C (our choice). Alone it changes nothing; for a live WebTV test. `v90m_k56.trn1b` says whether TRN1B went out; calling: ignored |
| `V90M_OPT_K56_ALAW` | 0x4000000 | an option (added in 0.8.0), off by default, **experimental**. Answering, with `V90M_MOD_K56` on an A-law line: K56flex offered there too (V.8bis with the CL's law octet 0xc0, INFO1c 0x009 taken, INFO1a 0x005, the training on A-law codes, data on the A-law tables at 0 dB; a 3 or 6 dB pad ends the call at the client's J24); see [limits.md](limits.md). Without it an A-law line offers no K56flex. Calling (0.8.0): our K56flex client on an A-law line (our MS's law octet A-law, INFO1c 0x009, MICA's data sign); without it an A-law line calls without K56flex |
| `V90M_OPT_X2_SERVER_RETRAIN` | 0x400000 | an option (added in 0.8.0), off by default. Answering, with `V90M_MOD_X2`: our upstream lost in data mode starts our retrain (spec X1). Calling: ignored (our client answers the server's Tone B in any case) |
| `V90M_OPT_X2_ALAW` | 0x2000000 | an option (added in 0.8.0), off by default. Answering, with `V90M_MOD_X2` on an A-law line: x2 offered there (INFO0a bit 21, the script XOR 0x2A). Calling: our x2 client on an A-law line, taking a server whose INFO0a has bit 21 |
| `V90M_OPT_X2_UP31200` | 0x8000000 | an option (added in 0.8.0), off by default. Answering, with `V90M_MOD_X2`: our record allows the client 31200 upstream (F37C). Calling: our MP offers 31200 when the server's record allows N 13 and our measure of the line (the downstream TRN) gives it |
| `V90M_OPT_K56_58_60` | 0x10000000 | an option (added in 0.8.0), off by default, **experimental**, either role, with `V90M_MOD_K56`: 58000 and 60000 (rate codes 14, 15) between two modems of this library only, on tables of our own construction (mu-law; 60000 not behind a 3 dB pad). Answering: served when the client's MP asks (without it, 56000 as before). Calling: our MP asks up to 60000 where the line allows. **Never set it on a line real clients call**: it serves private tables no other modem has |
| `V90M_OPT_V23_HALF` | 0x20000000 | an option (added in 0.8.0), off by default, either role, only with `V90M_MOD_V23` (without it, nothing): V.23 half duplex, the forward channel both ways one end at a time, offered in V.8 as V.23 half duplex in place of V.23 duplex; turned round with `v90m_v23_rts`, see "V.23" below |
| `V90M_OPT_V23_CALLER_FWD` | 0x40000000 | an option (added in 0.8.0), off by default, either role, only with `V90M_MOD_V23`: the calling end sends the 1200 bit/s forward channel and the answering end the 75 bit/s backward one; V.8 cannot say which end sends forward, so both ends must be set alike |
| `V90M_OPT_V34_NO_3429` | 0x80000000 | an option (added in 0.8.0), off by default, either role, V.34: no 3429 symbols a second, the call as 0.7.x made it, sample for sample. From 0.8.0 V.34 offers 3429 (33600 bit/s) besides 2400, 3000 and 3200 by default: our INFO0 says it supports 3429 and may send it (V.34 Table 14 bits 14 and 19), and Phase 2 takes it where the far modem says the same and the probing favours it. For a host whose line or far modem misbehaves at 3429. From 0.9.0 it covers V.90's and V.92's V.34 upstream too, either role: answering, our INFO0d says the upstream may be at 3429 (V.90 Table 7 bit 40, with bits 14 and 19) and INFO1d projects a rate for 3429 to a caller whose INFO0a has bits 14 and 19; calling, our INFO0a has those bits and INFO1a takes 3429 when INFO1d projects it the most (the higher symbol rate on a tie); with the bit, 3000 and 3200 as 0.8.0 had them, but that the answerer's INFO0d says 1664 points (bit 25) either way from 0.9.0 and its INFO1d is the band model's (V.92's PCM upstream has no such symbol rate). x2's and K56flex's upstream (3200 baud, as their clients are built) and a calling K56flex agreement are without 3429 whatever it says; answering with x2 offered (from 0.8.2) or K56flex agreed, our INFO0a offers 3429 without the bit: an x2 client goes x2 as before, only a client that takes K56flex up is held to 3200, and a caller that goes on as V.34 may get 3429 |

What each does in each role: [answering.md](answering.md),
[calling.md](calling.md), and the header's comments above `v90m_role` and
`V90M_MOD_BELL103`.

## Sample I/O

```c
int v90m_process_g711(v90m_t *m, const uint8_t *rx, uint8_t *tx, size_t n);
int v90m_process_lin_rx(v90m_t *m, const int16_t *rx, uint8_t *tx, size_t n);
int v90m_process_linear(v90m_t *m, const int16_t *rx, int16_t *tx, size_t n);
```

`n` received samples in, `n` samples to send out. Any `n`, 1 included: the
result does not depend on how the samples are cut into blocks. Use one of
the three for a call: `_g711` codewords both ways (the interface for a
codec, and the one V.90 / V.92 need); `_lin_rx` a receive side in 16-bit
linear (Table 1 scale: what `v90m_g711_decode` gives), codewords out;
`_linear` linear both ways (a PCM modulation then sends the linear value of
its codewords). Return `V90M_OK`, or `V90M_EINVAL` (m NULL, or rx or tx
NULL with n > 0). A `v90m_destroy` from a callback ends the block early
(above). See [line-interface.md](line-interface.md).

### G.711

| | |
|---|---|
| `uint8_t v90m_g711_encode(int alaw, int16_t linear)` | the nearest codeword |
| `int16_t v90m_g711_decode(int alaw, uint8_t codeword)` | its linear value |

On the scale of V.90 Table 1 (16-bit, the scale the modem works in);
`alaw` 0 = mu-law, 1 = A-law.

## Events and state

`v90m_event`, reported to `on_event` from inside `v90m_process_*()` right
after the sample at which the change happened, before the next one is
processed. The list may grow in a later version, so a `switch` over
`v90m_event` wants a `default:`.

| | |
|---|---|
| `V90M_EV_CONNECTED` (1) | data mode reached: `v90m_state` has the modulation and rates |
| `V90M_EV_RATES` | the rates or the modulation changed (renegotiation, retrain) |
| `V90M_EV_DATA_STOPPED` | data stopped moving (retrain, rate renegotiation) |
| `V90M_EV_DATA_MOVING` | data moves again both ways (error control: say so to V.42) |
| `V90M_EV_ENDED` | the modem stopped: see `v90m_state.end` |
| `V90M_EV_NEGOTIATION` | (added in 0.8.0; only with `V90M_OPT_NEG_EVENTS`) before data mode is reached, something changed of what `v90m_get_negotiation` tells, of `v90m_diag`'s `phase` or `selected`, or `v90m_state.used_v8`. The last one shares its sample with, and comes before, `V90M_EV_CONNECTED`; `v90m_diag.data_reached` already reads 1 in it |
| `V90M_EV_DECISION` | (added in 0.9.0; only with `V90M_OPT_DECISION_EVENTS`) the modem decided something about the line: a renegotiation, a retrain, a rate, giving up, or not to act; `v90m_get_decision` has the record (see "The link supervisor's decision records"). Raised at the end of the `v90m_process_*` block the decision came in, one event a record, after that block's other events |

`void v90m_get_state(const v90m_t *m, v90m_state *st)`: cheap, fine to read
after every sample, and after the end (`end` says why).

| `v90m_state` | |
|---|---|
| `connected` | data mode reached, and kept through retrains |
| `moving` | user data moves both ways now |
| `retraining` | a retrain is under way (connected, no data moves); 0 in a rate renegotiation |
| `modulation` | `v90m_conn` in force (during a retrain: the one before) |
| `tx_bps`, `rx_bps` | our transmit / receive rate (rx = tx where symmetric) |
| `used_v8` | the far modem spoke V.8 |
| `odp_bypass` | answering, V.92 9.3.1: the caller skips V.42's ODP / ADP (start the V.42 endpoint without detection); calling: 0 |
| `end` | `v90m_end` |

### `v90m_conn` (the modulation of a connection)

`V90M_CONN_NONE` 0, `V90M_CONN_V21` 1, `V90M_CONN_V22` 2,
`V90M_CONN_V22BIS` 3, `V90M_CONN_V90` 4, `V90M_CONN_V34` 5,
`V90M_CONN_V32BIS` 6, `V90M_CONN_V92` 7, `V90M_CONN_BELL103` 8,
`V90M_CONN_BELL212A` 9 (V.22 at 1200 bit/s begun on the 2225 Hz Bell answer
tone), `V90M_CONN_X2` 10 (x2: PCM downstream, `tx_bps` 32000 to 56000;
V.34 upstream; as a caller, 0.8.0, the same call from the other end:
`rx_bps` the PCM downstream, `tx_bps` our V.34 upstream),
`V90M_CONN_K56FLEX` 11 (K56flex: PCM downstream, `tx_bps`
32000 to 56000 in steps of 2000, the figure a Rockwell modem prints, or
58000 / 60000 with `V90M_OPT_K56_58_60`; V.34
upstream in `rx_bps`; as a caller, 0.8.0, `rx_bps` the PCM downstream and
`tx_bps` our upstream), `V90M_CONN_HST` 12 (HST: `tx_bps` the channel we
send on, `rx_bps` the one we receive; they swap at a channel reversal;
`tx_bps` 9600 at `CONNECTED`, the opening rate, then the best agreed rate
after the retrain that follows MNP's LRs), `V90M_CONN_V23` 13 (V.23: `tx_bps` 1200
and `rx_bps` 75 answering, the other way round calling). The last six were
appended;
the values above them stay as they were.

### `v90m_end`

| | |
|---|---|
| `V90M_END_NONE` (0) | |
| `V90M_END_FAILED` | no connection was made (start-up failed) |
| `V90M_END_LOST` | the connection was lost (any loss once connected but those below) |
| `V90M_END_CLEARDOWN_FAR` | the far modem cleared down |
| `V90M_END_CLEARDOWN_OURS` | after `v90m_cleardown()` |
| `V90M_END_NO_ANSWER_TONE` | calling only: no answer tone came |
| `V90M_END_NO_JM` | calling only: ANSam came, but no JM in answer to CM (V.8) |
| `V90M_END_NO_COMMON` | V.8 found no modulation in common with the far modem |
| `V90M_END_RETRAIN_FAILED` | V.90 / V.92, V.34 (either role) (appended): a retrain failed (in its Phase 2, 3 or 4), or one more was due past the limit (see `v90m_retrain`; answering V.90 / V.92 / V.34: after data mode only, a start-up that never reached it ends `V90M_END_FAILED`, from 0.8.0); answering x2: the client asked for a retrain in data mode or its rate change (its Tone A), which x2 cannot serve (0.8.0: x2 retrains, spec X1; one more due past the two a call, the client's or ours, among them the deaf watchdog's, ends it so); answering HST, holding the back channel at the lowest agreed rate: 3 failed retrains within 10 s, or the 4th loss of data mode within 30 s |
| `V90M_END_X2_FAILED` | answering (appended): the client took up x2 (its marker came) and the x2 start-up, or a rate change of the client's, did not complete |
| `V90M_END_K56_FAILED` | answering (appended): K56flex was agreed and went past the point of no return (our INFO1a flagged), and the start-up, a rate renegotiation or a retrain of the client's did not complete, or the client retrained a third time in a row |
| `V90M_END_HST_FAILED` | answering (appended): an HST call had no MNP link within its limit, 15 s after HST began (a host that did not clear down when the endpoint gave up, `V90M_EC_R_NO_EC`) |

On an HST call in data mode no call stays up without the far modem's
signal for more than 12 s (`V90M_END_LOST`); the far modem's MNP LD ends
it with `V90M_END_CLEARDOWN_FAR` once its carrier goes (2 s at most).

## Stats

`void v90m_get_stats(const v90m_t *m, v90m_stats *st)`:

| `v90m_stats` | |
|---|---|
| `modulation`, `tx_bps`, `rx_bps` | as in the state |
| `snr_db10` | receiver signal to error, 0.1 dB, 0..600; -1 = none. While connected, the engine's figure, in a retrain too; where it has none, the last measured while data moved. After the end of the call, that last value (-1 only if none was measured this call), until `v90m_reset` |
| `rtd` | round-trip delay measured in the handshake, samples; -1 = none (answering: V.34, V.90, V.92, x2, K56flex; calling: V.32bis, V.34, V.90, V.92); live or kept as `snr_db10` is |
| `echo_delay` | answering V.90 / V.92 / x2 / K56flex: in use (configured or measured) by the engine running now, during a retrain or after the end the call's; samples; -1 = none, and always -1 calling |
| `retrains` | begun, this call |
| `renegotiations` | rate renegotiations that stopped the data, this call: counted when data moves again, when it becomes a retrain, or when the call ends in it; a cleardown's stop, ours or the far end's, is not one (answering: V.34, V.90, V.92, x2, K56flex, V.32bis from 0.9.0; calling: V.32bis, V.34, V.90, V.92) |
| `reversals` | (appended in 0.7.0) HST: channel reversals, this call; 0 otherwise |

`v90m_stats` grew in 0.7.0 (`reversals`, appended): rebuild against the
new header. The V.34 transmit cap's status is `v90m_get_v34_cap` (below).

`int v90m_get_mp_snr(const v90m_t *m)` (added in 0.8.0): our receiver's
signal to error as the start-up made our MP, the figure our receive rate was
first chosen from; 0.1 dB, 0..600; -1 = none (modulations other than answering
V.34 and V.90 and calling V.34; before the first MP; `m` NULL). Start-up only:
a renegotiation does not change it; through a retrain's Phase 2 the last
start-up's, from its Phase 3 -1 until that start-up's MP. `snr_db10`
above is what the receiver measures now, in data mode: after a retrain or
renegotiation, or on a line gone bad, it can read far lower than what the
rate was built on (a call read 5.7 dB where its MP was built on 36.6 dB).
Kept until `v90m_reset`; a function of its own, so that `v90m_stats` keeps
its size. From 0.8.0 `rtd` keeps the last measured round trip through a
retrain's Phase 2 that has not measured one (it read 0).

## Start-up diagnostics

Added in 0.6.1. `void v90m_get_diag(const v90m_t *m, v90m_diag *d)`: how
far the call got, what it chose and why it ended, either role, in one
place, for a log line such as `start-up failed (P2D_ERR_INFO1A, phase2,
V.92)`. Cheap, fine after every sample, and kept after the end until
`v90m_reset`. A struct and a function of their own: `v90m_state` and
`v90m_stats` keep their size within 0.6 (a program built against 0.6.0
runs on 0.6.1's shared library). `v90m_diag` kept its size from 0.6.1 to
0.7.6; 0.8.0 appends `sd_phase48` (16 -> 20 octets): rebuild against the
new header.

**The start-up failed if, and only if, the call ended and data mode was
never reached**: `v90m_state.end != V90M_END_NONE && !d.data_reached`. A
retrain that fails after data mode (`V90M_END_RETRAIN_FAILED` in the
retrain's Phase 2, 3 or 4) is not a start-up failure: `data_reached` is 1
(and `phase`, the furthest reached, `data`). So in C:

```c
v90m_state st; v90m_diag d;
v90m_get_state(m, &st); v90m_get_diag(m, &d);
if (st.end != V90M_END_NONE && !d.data_reached)
    log("start-up failed (%s, %s, %s)", v90m_err_name(d.error),
        v90m_phase_name(d.phase), v90m_conn_name(d.selected));
```

| `v90m_diag` | |
|---|---|
| `error` | why the call ended, as the modem's engines say it: `v90m_err_name(error)`. 0 while the call goes on, and after an orderly cleardown (ours or the far end's, `V90M_END_CLEARDOWN_OURS` / `_FAR`) once data mode was reached. A start-up that failed: the deepest cause with a name (an engine's own, such as `P2D_ERR_INFO1A`, or the modem's own limit, such as `ANS_ERR_TIMEOUT`). After data mode: how the call was lost (`P34_ERR_CARRIER`, `ANS_ERR_RETRAINS`, ...) |
| `phase` | `v90m_phase`: the furthest phase the call reached, in the order of the enum; it never goes back (a retrain's Phase 2 leaves it as it was) and is kept after the end. V.92's and V.34's failed trainings are retrains: a V.92 call whose training failed in Phase 3 and which died in the retrain's Phase 2 reads `phase3`, its `error` the final cause (`P2D_ERR_REV`, say) |
| `selected` | `v90m_conn`: the modulation chosen, from V.8's JM or, for a modem without V.8, once its signal is heard, whether or not its training finishes; `V90M_CONN_NONE` before. It then follows the call to the modulation in force: V.92 once Phase 2 agrees PCM upstream, V.34 once a V.90 caller's INFO1a selects it, x2 or K56flex at their point of no return, the connection's once connected. V.8's V.22 item (V.22 or V.22bis): `V90M_CONN_V22BIS` until the connection says which |
| `data_reached` | 1 once data mode was reached this call (user data moved both ways: `v90m_state.moving`), kept after the end |
| `sd_phase48` | (0.8.0) answering V.90: where our first Sd left our port against the start of the caller's Ja at our port, modulo 48 samples (an Agere's verdict on our TRN1d is a function of it); Ja's start as timed from the first Ja frame our receiver decodes (Ja's own, or a whole DIL descriptor after it). 0..47 from Phase 3's Sd on (the last Phase 3's after a retrain); -1 before, calling, and in every other modulation. For the host's log of a FRITZ!Box / Agere call |

`v90m_phase` (its `v90m_phase_name` in brackets):

| | |
|---|---|
| `V90M_PHASE_NONE` (0, `none`) | before the first sample |
| `V90M_PHASE_TONE` (`tone`) | answering: the silence and our answer tone (with K56flex, V.8bis before them); calling: listening for the answer tone |
| `V90M_PHASE_V8` (`v8`) | V.8: CM, JM, CJ |
| `V90M_PHASE_PHASE2` (`phase2`) | V.34, V.90, V.92, x2, K56flex: Phase 2, a retrain's too |
| `V90M_PHASE_PHASE3` (`phase3`) | ... Phase 3 |
| `V90M_PHASE_PHASE4` (`phase4`) | ... Phase 4 |
| `V90M_PHASE_TRAIN` (`train`) | V.21, V.22, V.22bis, V.32bis, Bell, which have no phases: their start-up; also a caller without V.8 being waited for, and calling, the wait for a pre-V.8 or Bell answerer's signal |
| `V90M_PHASE_DATA` (`data`) | data mode, rate renegotiations included (and V.22bis's and V.32bis's retrains) |

`const char *v90m_phase_name(v90m_phase p)` and `const char
*v90m_conn_name(v90m_conn c)`: short names for a log line, never NULL,
`"?"` outside the enum, the same within 0.7.x. Modulations: `none`,
`V.21`, `V.22`, `V.22bis`, `V.90`, `V.34`, `V.32bis`, `V.92`, `Bell 103`,
`Bell 212A`, `x2`, `K56flex`, `HST`.

`const char *v90m_err_name(int code)`: the name of an `error`, `"none"`
for 0, `"?"` for a number that is no error; never NULL. The names are
diagnostic text, not an enum: the numbers behind them may change in any
version, the names do not within 0.7.x. Most are the engines' own (the
header named in brackets, for the detail); `make check` fails when an
engine's header has an error without its name here
(`tools/check-diag-names.sh`):

| prefix | where | names |
|---|---|---|
| `V8_ERR_` | V.8, either role | `NO_TONE` (calling: no answer tone), `NO_JM` (calling: ANSam, no JM in answer to CM), `NO_COMMON` (nothing in common), `NO_CM` (answering: a caller without V.8, and neither V.22 nor V.21 offered) |
| `V21_ERR_` | V.21, Bell 103 | `NO_CARRIER` (the far carrier never held), `CARRIER` (lost in data mode) |
| `V22_ERR_` | V.22bis, V.22, Bell 212A | `NO_ANSWER` (the start-up did not complete in time), `HANDSHAKE` (it failed), `RETRAIN` (a retrain in data mode never completed), `CARRIER` (lost in data mode) |
| `V32_ERR_` | V.32bis, either role (v32/v32.h) | `NO_TONE`, `TRAIN`, `NO_RATE`, `CARRIER` |
| `P2D_ERR_` | answering V.90 / V.92 Phase 2 (modem/p2d.h) | `INFO0`, `REV`, `TONE_A`, `INFO1A`, `PCM_UP`, `TIME` |
| `P34_ERR_` | answering V.90 Phases 3, 4, data (modem/p34d.h) | `NO_S`, `JA`, `UINFO`, `NO_S2`, `DIL_END`, `CPT`, `CP`, `RATE`, `B1`, `CLEARDOWN`, `CARRIER`, `HANGUP` |
| `V92D_ERR_` | answering V.92 with PCM upstream (v92/v92_p34d.h) | `NO_RU`, `JA`, `UINFO`, `NO_SU`, `CPT`, `DESIGN`, `CPU`, `B1`, `CLEARDOWN`, `HANGUP`, `CARRIER` |
| `P2N_ERR_` | answering V.34 Phase 2 (modem/p2ans.h) | `INFO0`, `REV`, `INFO1C`, `NO_RATE`, `TIME` |
| `DX_ERR_` | V.34 Phases 3, 4, data, either role (modem/v34dx.h) | `CFG`, `NO_S`, `RATE`, `B1`, `CLEARDOWN`, `CARRIER`, `HANGUP` |
| `V34A_ERR_` | answering V.34 (modem/v34ans.h) | `PHASE2`, `TRAINING` (only where Phase 2's or the training's own cause is missing), `RETRAINS`, `CLEARDOWN`, `CARRIER`, `HANGUP` |
| `X2D_ERR_` | answering x2 (modem/x2d.h) | `CFG`, `NO_J`, `NO_S4`, `NO_MP`, `RATE`, `PAD`, `UP`, `NO_E`, `B1`, `CARRIER`, `RENEG`, `HANGUP`, `RETRAIN` |
| `K56D_ERR_` | answering K56flex (modem/k56d.h) | `CFG`, `NO_S`, `NO_J`, `J`, `NO_MP`, `RATE`, `NO_E`, `B1`, `CARRIER`, `RENEG`, `CLEARDOWN`, `HANGUP` |
| `P2L_ERR_` | calling V.34 / V.90 / V.92 Phase 2 (modem/p2call.h) | `INFO0`, `REV`, `INFO1A`, `NO_RATE` |
| `V34O_ERR_` | calling V.34 (modem/v34orig.h) | `PHASE2`, `TRAINING` (as V.34 answering's), `RETRAINS`, `CLEARDOWN`, `CARRIER`, `HANGUP` |
| `V90A_ERR_` | calling V.90 / V.92 (modem/v90a.h) | `PHASE2` (as above), `SD`, `TRAIN`, `JD`, `JDP`, `DIL`, `RI`, `PHASE4`, `B1D`, `RATE`, `CLEARDOWN`, `HANGUP`, `CARRIER`, `JP`, `CPD`, `RETRAINS` |
| `ANS_ERR_` | the answering modem's own | `TIMEOUT` (a phase ran past its limit: the backstop of Phases 2, 3 and 4, a K56flex retrain's time), `RETRAINS` (one more retrain was due past the limit; HST: the retrains at the lowest agreed rate failed), `START` (the next engine could not start with what was agreed), `K56_RETRAIN` (the K56flex client's retrain did not take K56flex up again), `HST_LINK` (HST: no MNP link within 15 s, `V90M_END_HST_FAILED`), `HST_CARRIER` (HST: the far modem's carrier went, the watchdogs' `V90M_END_LOST`) |
| `ORIG_ERR_` | the calling modem's own | `TIMEOUT` (the start-up ran past the calling modem's limit for its phase: no modulation after ANS, no Bell answerer, V.32bis, V.34, V.90) |

## The V.34 transmit cap

Added in 0.6.2. `void v90m_get_v34_cap(const v90m_t *m, v90m_v34_cap *c)`:
answering, V.34 (and V.34 selected by a V.90 caller's INFO1a), what the
caller said of our transmit direction and whether `V90M_OPT_V34_TX_CAP`
acted on it, for the host's count in [answering.md](answering.md), "The
V.34 transmit cap". From the last Phase 2 and Phase 4 of the call, kept
after the end until `v90m_reset`; cheap, fine after every sample. All
three are 0 when calling, on any other call (x2 and K56flex included) and
before V.34 training began. A struct and a function of their own, as
`v90m_get_diag`: `v90m_stats` keeps its size within 0.6, and so does
`v90m_v34_cap` from 0.6.2 on.

| `v90m_v34_cap` | |
|---|---|
| `proj_bps` | the caller's own projection for our transmit direction at the symbol rate in use, bit/s (2400 x INFO1c bits 30:33, or INFO1a bits 30:33 of Table 11/V.90 when a V.90 caller selected V.34), from the last Phase 2; 0 = none |
| `ask_bps` | the maximum the caller's MP asks of our transmit direction, bit/s, from the last Phase 4; 0 until its MP came; after a cleardown (ours or the caller's, whose MPs carry no rate), and in a renegotiation until the new MP comes, the one data mode last began with |
| `capped` | 1 when `V90M_OPT_V34_TX_CAP` lowered our MP's offer below what it would have been without it (`proj_bps` below our ceiling); 0 otherwise, and always without the option |

A caller that "asked above its own projection" is `c.ask_bps > c.proj_bps
&& c.proj_bps > 0`.

## Who began a renegotiation or retrain

Added in 0.7.1. `void v90m_get_restarts(const v90m_t *m, v90m_restarts
*r)`: of `v90m_stats.renegotiations` and `retrains`, those the far modem
began and ours, with the cause of the last one and where it began; either
role, every modulation that has them. Cheap, fine after every sample, kept
after the end until `v90m_reset`. A struct and a function of their own, as
`v90m_get_v34_cap`: `v90m_stats` keeps its size within 0.7, and so does
`v90m_restarts` from 0.7.1 on. For a host that logs, say, "renegotiation
(far) at 22.4 s": a WebTV box's own modem renegotiating every 22 s reads
`reneg_far` rising, with the rates unchanged.

| `v90m_restarts` | |
|---|---|
| `reneg_ours`, `reneg_far` | rate renegotiations, counted as `v90m_stats.renegotiations` is (they add up to it): the far end's when its signal stopped the data (its S, its Rd or Ru, V.32bis's preamble; x2's and K56flex's clients, which alone begin them, always), else ours |
| `retrain_ours`, `retrain_far` | retrains begun (V.22bis's counted when they complete: one that never does is in neither; they add up to `v90m_stats.retrains`; calling, after a V.22bis or V.32bis call has ended, where that reads 0, these still read the call's): the far end's when its signal began it (Tone A or Tone B, V.32bis's 1800 Hz or AC, V.22bis's S1, K56flex's tone B, an x2 client's Tone A, which ends the call (from 0.8.0); HST: its 0x2R or 0x3R carried out with a training, our grant of its request or the training it holds forward for ours), else ours |
| `retrain_host` | of `retrain_ours`, those `v90m_retrain` asked for |
| `last` | `v90m_cause` of the one begun last (a renegotiation once it counts); `V90M_CAUSE_NONE` before the first |
| `last_retrain` | 1: that one is a retrain; 0: a renegotiation |
| `last_ms` | where it began (a renegotiation: where the data stopped), ms from the first sample since `v90m_create`, `v90m_init` or `v90m_reset` (it wraps after 2^32 samples, 6.2 days); 0 with `V90M_CAUSE_NONE` |

`v90m_cause` (its `v90m_cause_name` in brackets):

| | |
|---|---|
| `V90M_CAUSE_NONE` (0, `none`) | none yet |
| `V90M_CAUSE_FAR` (`far`) | the far modem began it |
| `V90M_CAUSE_OURS` (`ours`) | ours: a step of a start-up, retrain or renegotiation failed or ran out of time (Phase 2's own retrains, a time limit of Phases 3 and 4 or of a renegotiation, a failed V.92 start-up, a calling V.90's failed Phase 3, 4 or renegotiation), HST's training after MNP's agreement and its upshifts, the calling V.90 / V.92 receiver's watch and (0.9.0) V.32bis's policy taking the rate back up once the line is good again, V.32bis's renegotiation asked for (`orig_renegotiate`) or one the far end never answered (then a retrain, also ours), or an engine that says no more |
| `V90M_CAUSE_RX_ERRORS` (`rx_errors`) | ours: our receiver's errors too many for the rate. V.34 and answering V.90: the rate drop (a renegotiation, or a retrain with no lower rate), and from 0.8.0 the error watch's first answer to a possible slip, a renegotiation at the same rates before any drop; V.92's upstream drop; the calling V.90 / V.92 receiver's watch (a renegotiation down, or a retrain); answering x2: a rate change's B1 more than 1 in 8 wrong, and from 0.8.0 a deaf upstream (its error over the rate's limit for 5 s in data mode; past two retrains `V90M_END_RETRAIN_FAILED`); V.32bis's (from 0.9.0 a renegotiation down to the rate the error allows, or at the lowest rate a retrain); HST's frame errors (our 0x2R one rate lower) |
| `V90M_CAUSE_RX_LOST` (`rx_lost`) | ours: our receiver lost the far end's data or signal (V.34's and answering V.90's dead receiver; HST holding back: the receiver out of data, or the forward carrier gone) |
| `V90M_CAUSE_HOST` (`host`) | ours: `v90m_retrain`, or (0.9.0) `v90m_renegotiate` |
| `V90M_CAUSE_RX_FRAMES` (`rx_frames`; added in 0.7.7) | ours: our V.34 receiver found itself out of step with the far end's data frames (V.34 in either role, and answering V.90's V.34 upstream): 0.7.7 retrained; from 0.8.0 a renegotiation at the same rates (`last_retrain` 0), whose B1 puts the frames back in about a second; x2 retrains on it and K56flex ends the call (0.8.0). The stream moved by whole symbols: on a packet bearer, a late packet played after the fill that took its place, or a clock jerk (Grandstream HT802v2's hourly SNTP sync). Before 0.7.7 such a call went on with 5 to 40 % of its bits wrong. The evidence that it does not fire otherwise is simulation (v34/README.md, "Resynchronisation"): a host should log it. The name has nothing to do with V.42's frame counter `v90m_ec_status.rx_frames` |

V.22bis's retrains are counted calling only (answering, `v90m_stats.retrains`
has none either). The far end's and the host's counts stop at 65535 (where
the far end's would, the ours, the totals less them, read too high). An
accepted `v90m_retrain` makes the next retrain counted the host's when it is
ours; any retrain counted after it settles the request (a far end's that came
first took its place). V.22bis (calling) counts a retrain once it is done;
`last_ms` is still where it began.

`const char *v90m_cause_name(v90m_cause c)`: never NULL, `"?"` outside the
enum, the same within 0.7.x.


## K56flex's version exchange

Added in 0.7.2. `void v90m_get_k56(const v90m_t *m, v90m_k56 *k)`:
answering with `V90M_MOD_K56`, what our V.8bis CL offered and what the
client's MS chose (see [answering.md](answering.md), "K56flex versions").
Settled when V.8bis ends (2 to 4 s into the call), kept after the end until
`v90m_reset`; cheap, fine after every sample. All 0 without
`V90M_MOD_K56`, on an A-law line without `V90M_OPT_K56_ALAW` (no V.8bis
there) and before V.8bis ended. Calling (0.8.0), the same fields from our
side: `offered` the versions our MS could select (2, or 3 with
`V90M_OPT_K56_V1`), `exchanged` our MS went out, `chosen` the version it
selected, `declined` the server's NAK, `agreed` its ACK(1); `profile`,
`law`, `trn1b` and `js_words` the training as we received it (`profile` 1
when TRN1C ran 12000 symbols or more, a real server's). A struct and a function of their own, as
`v90m_get_restarts`: `v90m_stats` keeps its size within 0.7. `v90m_k56`
kept its size from 0.7.2 to 0.7.6; 0.8.0 appends four fields (20 -> 36
octets): rebuild against the new header.

| `v90m_k56` | |
|---|---|
| `offered` | the versions our CL offered, a mask (bit 0 version 1, bit 1 version 2): 3 by default, 2 with `V90M_OPT_K56_V2_ONLY`; 0 when no CL went out (the caller sent no CRd) |
| `exchanged` | 1: the client's MS selected K56flex (it carried the K56flex block) |
| `chosen` | the version that MS selected: the highest version bit of its version octet (the octet's low five bits; 0x20 and 0x40 are not versions), 1 or 2 (3 to 5 for bits not yet defined); 0 with no such MS, or no version bit in it |
| `declined` | 1: we declined it (version 1 without `V90M_OPT_K56_V1`: V.8bis NAK(3)); V.8 followed as without K56flex |
| `agreed` | 1: we acknowledged it (ACK(1)); K56flex's Phase 2 follows, and the call is `V90M_CONN_K56FLEX` once the client's INFO1c takes it up |
| `profile` | (0.8.0; this and the next three are 0 until K56flex's start-up, after our flagged INFO1a, has run in the call) its training: 0 SM56's lengths, 1 a real server's (`V90M_OPT_K56_REAL`) |
| `law` | its downstream: 0 mu-law, 1 A-law (`V90M_OPT_K56_ALAW`) |
| `trn1b` | 1: TRN1B was sent (0 with `V90M_OPT_K56_V1_NO_TRN1B` and a version-1 MS) |
| `js_words` | J words (32 symbols each) our Js carried: 4 with SM56's profile; with the real one, until the client's S was heard and 0.3 s more |

A WebTV Plus of early flash (version 1 alone) is expected to read `offered
3, exchanged 1, chosen 1, declined 1, agreed 0` and connect in V.34 (from
the disassembly of its controller, V1.101, and the simulator; not yet seen
on a live call); a version-2 client
`3, 1, 2, 0, 1`; before 0.7.2 (or with `V90M_OPT_K56_V2_ONLY`) the WebTV
read `2, 0, 0, 0, 0`: it dropped our CL without a word.

## x2's figures

Added in 0.8.0. `void v90m_get_x2(const v90m_t *m, v90m_x2 *x)`: with
`V90M_MOD_X2`, what the x2 start-up took up, kept after the end until
`v90m_reset`; cheap. All 0 without x2 (`marker` -1). The header's
comments give each field; when calling (our x2 client, 0.8.0) the same
fields read from our side:

| `v90m_x2` | answering | calling |
|---|---|---|
| `offered` | x2 offered in this call | x2 offered (on an A-law line only with `V90M_OPT_X2_ALAW`) |
| `law` | 1: A-law x2 | 1: A-law x2 |
| `marker` | the client's start-up marker (0x4d from a Courier) | the marker we sent, 0x4d |
| `retrains_far`, `retrains_ours` | the client's Tone A / ours | the server's Tone B / ours |
| `rec_w0`, `rec_w1` | our record's words 0 and 1 | the server's record as we received it |
| `asked_index` | the index of the client's latest MP | the index of our latest MP |
| `cap_ignored` | MPs asking more than `max_down_bps`, served | 0 |
| `up_bps` | the client's upstream | our upstream |

## Quick Connect

Added in 0.7.4. `void v90m_get_qc(const v90m_t *m, v90m_qc *q)`:
answering, what V.92's Quick Connect did in the call (see
[answering.md](answering.md), "V.92 Quick Connect"). Settled field by
field as the call goes, kept after the end until `v90m_reset`; cheap, fine
after every sample, also from a callback. All 0 when calling and, but for
`v8bis_ack` (V.8bis comes first), before a QC1a has been heard. A struct
and a function of their own, as `v90m_get_k56`: `v90m_stats` keeps its
size within 0.7, and so does `v90m_qc` (ten ints). Quick Connect is part
of `V90M_MOD_V92`; `V90M_OPT_NO_QC` turns it off. The QC1a reported is the
first heard in the call, the one acted on: a QC1a sent again after a
fallback is not taken.

| `v90m_qc` | |
|---|---|
| `heard` | 1: a QC1a (two equal copies) during our answer tone, whether or not we acted on it (with `V90M_OPT_NO_QC` or after K56flex was agreed it is heard and ignored) |
| `uqts` | its UQTS (WXYZ) as the Ucode QTS uses, 61 to 87; -1 for WXYZ 1111 (a call coming off modem-on-hold) or an octet that is not an analogue modem's QC1a: ignored, and V.8 goes on; 0 when not heard |
| `lapm` | its P bit (LAPM asked for); 0 when not heard |
| `accepted` | 1: we answered it with QCA1d, QTS and ANSpcm |
| `level_db10` | the ANSpcm level our QCA1d named (LM), in 0.1 dBm0: -95, -120, -150 or -180; 0 when not accepted |
| `toneq_ms` | milliseconds from the end of our QCA1d to the start of the caller's TONEq (a run that began within the 2 s, so 1 to 2000; it may be taken up to about 2.1 s); 0 for none |
| `fallback` | 1: no TONEq within 2 s: our answer tone again and V.8 (9.2.4.3) |
| `bypass` | `v90m_state.odp_bypass` once a QC1a is heard: V.42's ODP / ADP skipped. For an accepted call without a fallback that is both P bits set (9.2.5); otherwise V.8's rule (V.92 at both ends, LAPM in CM and JM, 9.3.1), so after a fallback it can be 1. 0 when no QC1a was heard, even where `odp_bypass` is 1 (a V.92 call that sent none) |
| `short_p2` | 0: short Phase 2 not run; 1: completed (9.4.1); 2: begun, then the full Phase 2 took over |
| `v8bis_ack` | 1: with `V90M_MOD_K56`, the client's V.8bis MS left the modulation to V.8 (no K56flex block) and got our ACK(1) (V.8bis 9.7, 9.9.1), with or without a QC1a after it. `v90m_k56.exchanged` still means the MS carried the K56flex block |

`odp_bypass` under Quick Connect: set when both P bits are (the caller's in
its QC1a, ours mirroring it in QCA1d), before Phase 2 is over; the V.42
endpoint should then start without ODP / ADP detection
([error-control.md](error-control.md)). Without a QC1a it is 0.7.3's rule.

A typical Quick Connect call reads `heard 1, uqts 70, lapm 1, accepted 1,
level_db10 -120, toneq_ms` between 1 and 2000, `fallback 0, bypass 1, short_p2
1`; one whose caller never sent TONEq, `heard 1, accepted 1, fallback 1,
toneq_ms 0, short_p2 0`.

## How a call ended after data mode

Added in 0.7.5. `void v90m_get_data_end(const v90m_t *m, v90m_data_end
*e)`: which of the modem's checks ended a call that had reached data mode,
and where it fired: in data mode, in a rate renegotiation (and which part of
it, who began it, how far it had come) or in a retrain. Answering V.34
(also when a V.90 caller's INFO1a selected it) and V.90; calling V.34.
Settled when the call ends (`v90m_state.end`), kept until `v90m_reset`;
cheap, fine after every sample, also from a callback. Nothing in it (`check`
`V90M_STOP_NONE`, `stage` `V90M_STAGE_NONE`, `reneg_far`, `reneg_ms` and
`snr_db10` -1, the rest 0) while the call goes on, after a start-up that
failed (`v90m_diag` says why), and for every other modulation (V.92, x2,
K56flex, HST, the calling V.90 modem and the older ones). A struct and a
function of their own, as `v90m_get_qc`: `v90m_stats` keeps its size within
0.7, and so does `v90m_data_end` from 0.7.5 on.

For the line a host logs when the call is over, "lost" can now say which
check and where:

```c
v90m_data_end x;
v90m_get_data_end(m, &x);
if (x.check != V90M_STOP_NONE)
    log("ended: %s in %s%s (renegotiation %s, %d ms in; asked %d, offered %d;"
        " SNR %.1f dB, level %.1f dB, quiet %d ms)",
        v90m_stop_name(x.check), v90m_stage_name(x.stage),
        x.stage == V90M_STAGE_RETRAIN ? v90m_phase_name(x.retrain_phase) : "",
        x.reneg_far < 0 ? "-" : x.reneg_far ? "far" : "ours", x.reneg_ms,
        x.far_ask_bps, x.our_rx_bps, x.snr_db10 / 10.0, x.level_db10 / 10.0,
        x.quiet_ms);
```

| `v90m_data_end` | |
|---|---|
| `check` | `v90m_stop`: which check ended the call (below) |
| `stage` | `v90m_stage`: where it fired (below) |
| `retrain_phase` | `V90M_STAGE_RETRAIN`: the retrain's phase, `V90M_PHASE_PHASE2`, `_PHASE3` or `_PHASE4`; otherwise `V90M_PHASE_NONE` |
| `reneg_far` | a renegotiation's stage: 1 the far end began it (its S), 0 we did (our rate drop, `v90m_cleardown`); otherwise -1 |
| `reneg_ms` | ... milliseconds from our first signal of it (V.34: our S; V.90: our Rd) to the end; 0 in `V90M_STAGE_RENEG_S`, before it; otherwise -1 |
| `tx_again`, `rx_again` | `V90M_STAGE_RENEG_B1`: 1 our transmitter was sending data again (our B1 out), 1 our receiver was (the far end's B1 had passed); otherwise 0 |
| `far_ask_bps` | a renegotiation's stage: the most the far end's MP (V.34) or CP (V.90) of it asked for our transmit, bit/s; 0 before one came (and in a cleardown's) |
| `our_rx_bps` | ... the most our MP of it offered for our receive (V.90: the upstream), bit/s; 0 before it went out (`_RENEG_S`, `_RENEG_TRAIN`) and in a cleardown's |
| `snr_db10` | our receiver's signal to error as the check fired, 0.1 dB, 0 to 600; -1 in `V90M_STAGE_RETRAIN` |
| `level_db10` | the far signal out of our receiver's equaliser against a 4-point symbol's, 0.1 dB, as the check fired; the signal watch counts below -120; 0 in `V90M_STAGE_RETRAIN` |
| `quiet_ms` | how long the signal watch had found the level below that, ms (it fires at about 500) |

`v90m_stop` (its `v90m_stop_name` in brackets):

| | |
|---|---|
| `V90M_STOP_NONE` (0, `none`) | no report |
| `V90M_STOP_SIGNAL` (`signal`) | our receiver's signal watch: the far signal 12 dB or more under its nominal for half a second (`P34_ERR_CARRIER`, `DX_ERR_CARRIER`: `V90M_END_LOST`). Answering V.90, from 0.8.0, also a renegotiation of ours whose Rd no S answered in V.90 9.6.1's time, and the one retrain that follows it (cause `rx_lost`) failing in its Phase 2 (`V90M_STAGE_RENEG_MP`, `level_db10` not low; `v90m_diag` names the Phase 2 failure, or `P34_ERR_CARRIER` for a second such Rd in the call): the caller has gone and the line brings noise or a tone in its place (docs/answering.md, "When the caller hangs up") |
| `V90M_STOP_B1` (`b1`) | the far end's B1 more than one bit in eight wrong, in a start-up's Phase 4. In a renegotiation that is a retrain of ours from 0.7.5 on (0.7.4 ended the call there, as lost) |
| `V90M_STOP_RATE` (`rate`) | no data signalling rate in common, or one that cannot be set up |
| `V90M_STOP_CLEARDOWN_FAR` (`cleardown_far`) | the far modem cleared down (a renegotiation's MP exchange whose MP carries no rate) |
| `V90M_STOP_CLEARDOWN_OURS` (`cleardown_ours`) | `v90m_cleardown` (the same, ours) |
| `V90M_STOP_RETRAINS` (`retrains`) | one more retrain was due past the limit (`V90M_END_RETRAIN_FAILED`); why it was due: `v90m_restarts.last` |
| `V90M_STOP_RETRAIN_FAILED` (`retrain_failed`) | a retrain's start-up failed (`V90M_END_RETRAIN_FAILED`); how: `v90m_diag.error` |
| `V90M_STOP_OTHER` (`other`) | another cause: `v90m_diag.error` |

`v90m_stage` (its `v90m_stage_name` in brackets):

| | |
|---|---|
| `V90M_STAGE_NONE` (0, `none`) | no report |
| `V90M_STAGE_DATA` (`data`) | data mode, no renegotiation under way |
| `V90M_STAGE_RENEG_S` (`reneg_s`) | a rate renegotiation: the far end's S heard, its S-bar not yet, nothing of ours sent |
| `V90M_STAGE_RENEG_TRAIN` (`reneg_train`) | ... our S, S-bar and TRN (V.34) or Rd, Rd-bar and TRN2d (V.90): before our MP |
| `V90M_STAGE_RENEG_MP` (`reneg_mp`) | ... the exchange of MP and MP' (V.90: of MP and CP, and the silence and Rt that a CPs asks for) |
| `V90M_STAGE_RENEG_B1` (`reneg_b1`) | ... E and B1: data had begun again in one direction or in none (`tx_again`, `rx_again`) |
| `V90M_STAGE_RETRAIN` (`retrain`) | a retrain (`retrain_phase`). A retrain due past the limit reads the stage it was due in instead |

`const char *v90m_stop_name(v90m_stop s)`, `const char
*v90m_stage_name(v90m_stage s)`: never NULL, `"?"` outside the enum, the
same within 0.7.x.

## The negotiation

Added in 0.8.0. `void v90m_get_negotiation(const v90m_t *m,
v90m_negotiation *n)`: what V.8 said, and which modulation the start-up is
on and why, either role, for a host that shows its owner why a modem does
not connect. `v90m_diag.selected` names a modulation only once it is
chosen; this also tells the fallbacks an answering modem tries on a caller
without V.8, before anything of the caller is heard. Cheap, fine after
every sample; a host that wants only the changes sets
`V90M_OPT_NEG_EVENTS` and reads it (and `v90m_get_diag`) at each
`V90M_EV_NEGOTIATION`. With m or n NULL it does nothing.

| `v90m_negotiation` | |
|---|---|
| `far_menu` | 1 once the far modem's V.8 menu was received: answering, its CM; calling, its JM. 0: the next four are 0. A menu that was sent but not understood is not told apart from none |
| `cm_modes`, `jm_modes` | `V90M_V8_*`, bit n for item n of Table 4/V.8: what the calling modem offered in CM, and what the answering modem's JM kept of it. Modulations the library does not have (V.23, V.17, ...) show in the CM |
| `cm_pcm`, `jm_pcm` | `V90M_V8_PCM_*`: PCM modem availability in CM and JM |
| `trying` | `v90m_conn`: the modulation the start-up is on. `V90M_CONN_V22BIS` for V.22 and V.22bis until the connection says which |
| `basis` | `v90m_basis`: `V90M_BASIS_V8` JM chose it; `V90M_BASIS_QC` answering, V.92 Quick Connect taken in V.8's place; `V90M_BASIS_HEARD` the far modem's signal for it was heard (x2 and K56flex too, which the client's own signals choose); `V90M_BASIS_TRYING` answering a caller without V.8, our fallback with nothing of the caller heard on it; `V90M_BASIS_NONE` with `V90M_CONN_NONE`, nothing yet |

An answering modem whose caller sends nothing, with V.22, V.21 and Bell
212A offered, reads `V.22bis` trying once V.8 has given up, `Bell 212A`
trying 4 s later (its answer tone; the V.22bis receiver goes on listening,
so both are on offer), and `V.21` trying 4 s after that. A V.21 caller that
first speaks after that silent wait reads `heard` only once connected.
`trying` and `basis` follow the call as `v90m_diag.selected` does and are
kept after the end, until `v90m_reset`.

`V90M_BASIS_V8` is told from the moment our JM names the modulation, which
can be before `v90m_state.used_v8` reads 1. Calling, `far_menu` turns 1
when JM is decoded, about 0.1 s before `trying` and `basis` name its choice. Not every event changes what
this function tells: most during training are changes of
`v90m_diag.phase`.

A V.92 Quick Connect that is taken ("Quick Connect" above) stands in V.8's
place with no CM or JM: `far_menu` stays 0 although `v90m_state.used_v8` is
1, and `trying` reads `V.90`, and `V.92` once a Phase 3 with PCM upstream
has begun (without PCM upstream it stays `V.90`), with `V90M_BASIS_QC`. One
that falls back goes on to V.8, whose menus are told as for any caller;
`used_v8` reads 0 again until its CM, so a caller that then sends none is
told as one without V.8 (`V90M_BASIS_TRYING`).

## All of it at once: `v90m_get_status`

Added in 0.8.0 (API-I1). `int v90m_get_status(const v90m_t *m,
v90m_status *s, size_t size)` fills one versioned struct with every status
the separate getters give: `state`, `stats`, `diag`, `v34_cap`,
`restarts`, `k56`, `x2`, `qc`, `data_end` and `negotiation`, each the very
struct its getter fills, with the same values at the same moment, and
`line`, the host's line events taken (below; it has no getter of its own)
(`test/api/test_getters_compat.c` checks it field for field through V.90,
V.92, x2 and K56flex calls, and `test_answer_hst` through HST's).

- Pass `sizeof(v90m_status)` as your program knows it. The library fills
  `min(size, its own sizeof)` octets: a program built against an older,
  smaller `v90m_status` gets exactly the prefix it knows, and the octets
  past it are not touched. A larger `size` (a program built against a
  later release) gets the rest zeroed, so members this library does not
  know read 0. `s->size` is set to the octets filled from the library's
  own struct.
- It returns the library's own `sizeof(v90m_status)` (so a program can
  tell a newer library), or `V90M_EINVAL` for a NULL `m` or `s` or a
  `size` under `sizeof(size_t)`, with nothing written.
- Members are only ever appended. A member struct that grows in a later
  release is appended again whole at the end, never grown in place, so
  the offsets a program was built with stay right.
- It costs the ten getters together: read it once a block (as
  `v90m_process_*` returns), not once a sample. Safe from a callback.

### The symbol rates (0.8.1)

Appended in 0.8.1, after `line` (the first members appended after 0.8.0;
0.9.0's `v90m_echo`, the link supervisor's, comes after them):

| member | |
|---|---|
| `int pad_080` | always 0. 0.8.0's struct ends with `line`, at 348 octets on a 64-bit host, padded to its `sizeof` 352 (344 with no padding on 32-bit): this member takes that padding, so that the members after it start at or past every 0.8.0 library's `sizeof` |
| `int tx_sym_rate` | the symbols a second of what we send |
| `int rx_sym_rate` | ... of what we receive |

Each is the data mode's, in force or last reached, like `state.tx_bps`:
0 before data mode, set when it is reached, held through a retrain or a
rate renegotiation and after the end, cleared by `v90m_reset`. A V.34
direction reads 2400, 2743, 2800, 3000, 3200 or 3429 (V.34 Table 1; this
modem uses 2400, 3000, 3200 and 3429). A PCM direction reads 8000 (its
symbols are the network's samples), so that 0 keeps meaning "no V.34-family
data mode": V.32bis, V.22bis, V.22, V.21, Bell, V.23 and HST read 0 both
ways.

| data mode | answering tx / rx | calling tx / rx |
|---|---|---|
| V.34 | the symbol rate / the same (this modem uses one rate both ways) | the same |
| V.90 (V.92 with V.34 upstream too) | 8000 / the caller's upstream, 3000, 3200 or (0.9.0) 3429 | upstream / 8000 |
| V.92 with PCM upstream | 8000 / 8000 | 8000 / 8000 |
| x2, K56flex | 8000 / the client's upstream, 3200 | 3200 / 8000 |

A V.90 caller whose INFO1a selects V.34 is a V.34 call (`V90M_CONN_V34`):
its rate both ways. With `V90M_OPT_V34_NO_3429`, or a far modem that does
not allow 3429, V.34 and V.90's upstream read 3200 at most.

Through a retrain the engine's figure stays until the retrain's Phase 3
begins; a retrain that settles on another symbol rate shows it from there,
a moment before its data mode (and before `tx_bps` changes). Read the
pair together with `state.modulation`.

A program that must tell whether the library it runs against knows these
members compares `v90m_get_status`'s return (the library's own `sizeof`)
with `offsetof(v90m_status, rx_sym_rate) + sizeof(int)`: a 0.8 library
returns less, and the two read 0 there (past its `sizeof`, zeroed).
`test/api/test_getters_compat.c` shows 3429 both ways at 33600 in a V.34
call, 3200 with `V90M_OPT_V34_NO_3429`, a V.90 call's upstream (3429, and
3200 with the option at both ends), V.92's,
x2's and K56flex's, and 0.8.0's size getting its prefix alone.

### The echo cancellers (0.9.0)

Appended in 0.9.0 after `rx_sym_rate`: `v90m_echo echo`, which
`int v90m_get_echo(const v90m_t *m, v90m_echo *e, size_t size)` also fills
(the link supervisor's stage 1, issue #23). It is versioned by size as
`v90m_get_phase2` is: pass `sizeof(v90m_echo)` as your program knows it;
the library fills `min(size, its own sizeof)` octets, zeroes the rest of a
larger size, sets `e->size` to the octets filled and returns its own
`sizeof(v90m_echo)`; `V90M_EINVAL` for a NULL `m` or `e` or a `size` under
`sizeof(size_t)`. It says where each echo canceller has put
the echo of what we send, and how much of it it takes away. A VoIP jitter
buffer that grows or shrinks moves that echo; once it leaves its canceller's
window it is no longer cancelled, the model fades (the loss rises) and the
SNR falls, and no lower rate mends it.

| member | |
|---|---|
| `size_t size` | the octets filled |
| `int valid` | 1: the figures are live: V.34 (either role), or the answering V.90 / V.92 modem's V.34 upstream, in data mode or a rate renegotiation. 0 otherwise (before data mode, in a retrain, after the end, every other modulation and the V.90 / V.92 caller), and every figure below -1 |
| `int in_db10, res_db10` | the received power into the cancellers and left after them, 0.1 dB below full scale (32767 squared); -1 for V.90, whose upstream does not measure them |
| `int near_delay` | samples from our sending to the start of the near canceller's 12 ms window |
| `int near_peak` | its strongest tap within that window; -1 while the model is empty |
| `int near_loss_db10` | the echo path's loss as modelled, 0.1 dB; -1 while the model is empty (a line with no echo) |
| `int far_delay, far_peak, far_loss_db10` | the same for the far canceller, the echo a round trip later (V.34 only, when the round trip is long enough for one); -1 when there is none |
| `int reserved0` | always 0: the struct ends on its alignment, so that a member appended later is never in padding a smaller build did not read (as `v90m_phase2_t`'s, #40) |

Cheap: fine to read after every sample, and safe from a callback.
`test/api/test_getters_compat.c` shows it at both ends of V.34 and V.90
calls, with a hybrid behind the caller and without.

The 0.7 getters (`v90m_get_state`, `v90m_get_stats`, `v90m_get_diag`,
`v90m_get_v34_cap`, `v90m_get_restarts`, `v90m_get_k56`, `v90m_get_x2`,
`v90m_get_qc`, `v90m_get_data_end`, `v90m_get_negotiation`) stay, as the
parts `v90m_get_status` is made of (owner's ruling D-F3): nsdiald, v90d
and every 0.7 program build unchanged. They are deprecated for new code
in favour of `v90m_get_status`; none is dropped in 0.8.

## V.90 / V.92 Phase 2: `v90m_get_phase2`

Added in 0.9.0. `int v90m_get_phase2(const v90m_t *m, v90m_phase2_t *p,
size_t size)` tells what the answering modem's V.90 / V.92 Phase 2 came
to: what each end said of itself (INFO0), what we projected for the
caller's upstream symbol rates (INFO1d), what the caller chose (INFO1a),
how far the line falls off at the top of the probing, and the rates the
call reached. It is there to see, on a bench or a live line, why a caller
took the upstream it took.

- Answering only. It is filled once a V.90 / V.92 Phase 2 has ended in
  this call, and stays until the next one begins: `V90M_ESTATE` before
  the first, and while a retrain's Phase 2 runs (its own result after);
  `V90M_ESTATE` for a call that never ran it (V.8 chose V.34, x2,
  K56flex, V.32bis ...). The calling side: `V90M_ENOTSUP`.
- Versioned by size, as `v90m_get_status`: pass `sizeof(v90m_phase2_t)`
  as your program knows it; the library fills `min(size, its own sizeof)`
  octets, zeroes the rest of a larger `size`, sets `p->size` to the octets
  filled, and returns its own `sizeof`. Members are only ever appended.
  `V90M_EINVAL` for a NULL `m` or `p` or a `size` under `sizeof(size_t)`.
  Nothing is written on any error. Safe from a callback.

| member | |
|---|---|
| `mode` | what INFO1a selected: `V90M_P2_V90` (Table 10: PCM down, V.34 up), `V90M_P2_V92` (Table 18/V.92: PCM both ways), `V90M_P2_V34` (Table 11: V.34 both ways) |
| `short_p2` | 1: V.92's short Phase 2 ran (no probing, no INFO1d: those members 0) |
| `info0_exchanged` | 1: this Phase 2 began with the INFO0 exchange. 0: a retrain's, which has none: `ours` is what we would have sent, `peer` holds only what the first one kept (`sr3429`, `allow3429`, `c1664`, `v92`), the rest 0 |
| `ours`, `peer` | our INFO0d and the caller's INFO0a (`v90m_info0`, below). `ours` is made again at the call from what the modem has now (its configuration and V.92 state), which is what this Phase 2's INFO0d said; it is not a copy kept from it |
| `info1d[6]` | INFO1d as we sent it, for 2400, 2743, 2800, 3000, 3200, 3429: `max_rate` (x 2400 bit/s, 0 "cannot be used"), `hi_carrier`, `preemph` |
| `info1d_min_pwr_red`, `info1d_add_pwr_red`, `info1d_freq_off` | INFO1d bits 12:14, 15:17 (dB) and 79:88 (0.02 Hz) |
| `info1d_table17`, `info1d_pcm_up` | 1: INFO1d went in Table 17/V.92's form (both INFO0s said V.92), whose bit 70 says PCM upstream is on offer (`info1d_pcm_up`) instead of carrying 3429's carrier |
| `up_sr`, `up_sym_rate` | INFO1a bits 34:36, the caller's upstream: 0..5 (2400 ... 3429) or 6 (PCM), and the same in symbols a second |
| `up_hi_carrier`, `up_preemph`, `up_max_rate` | INFO1d's entry for that rate, which the upstream takes (Table 10 bits 34:36); 0 for PCM |
| `down_sr`, `info1a_hi_carrier`, `info1a_preemph`, `info1a_max_rate` | Table 11's (V.34 mode): our transmitter's rate, carrier, filter and projection; `down_sr` 6 and the rest 0 in V.90 / V.92 |
| `info1a_md_len`, `info1a_uinfo`, `info1a_freq_off` | INFO1a bits 18:24 (x 35 ms), Table 10's 25:31 (the 2-point train's Ucode), bits 40:49 (0.02 Hz) |
| `probed`, `tilt_valid`, `tilt_db10` | the probing we received: its 3750 Hz tone against the tones' mean level from 600 to 3300 Hz, 0.1 dB (valid when both are above 0), what INFO1d's 3429 gate reads |
| `build_tilt_db10`, `build_force3429` | this library's build: the gate's threshold (`P2D_3429_TILT_DB10`, default -30: 3429 is projected under 3000 / 3200 when `tilt_db10` is below it) and the bench's `P2D_3429_FORCE` (1: 3429 projected strictly over every other rate whenever the caller allows it) |
| `up_bps`, `down_bps` | the data mode's rates (`v90m_state`'s `rx_bps`, `tx_bps`) |
| `mp_up_max_bps`, `mp_up_rates` | V.90 mode: our last MP's upstream ceiling (bits 24:27 x 2400) and rates (bits 36:48, bit 0 = 4800) |
| `cp_up_rates`, `cp_down_bps` | V.90 mode: the caller's last CP, its upstream rates (bits 36:48) and the downstream rate it asked |
| `reserved0` | always 0. The members before it end 4 octets short of an 8-octet boundary; it fills them, so that a member appended later changes `sizeof` on 64-bit hosts too (276 octets with a 32-bit `size_t`, 280 with a 64-bit one) |

The rates (`up_bps` to `cp_down_bps`) are live: what they are at the call,
not what Phase 2 left (a rate renegotiation moves them).

`v90m_info0`: `bits`, the sequence from bit 12 on with bit n at bit n - 12
(INFO0d's 12..41, INFO0a's 12..28, the caller's parsed and coded again);
then decoded: `sr2743`, `sr2800`, `sr3429` (bits 12, 13, 14: supported in
V.34 mode), `allow3429` (bit 19: 0 says transmission at 3429 is
disallowed), `max_sr_diff` (bits 21:23), `c1664` (bit 25), `v92` (INFO0d
bit 27, INFO0a bit 26), `up3429` (INFO0d bit 40: V.90 with an upstream at
3429; 0 for INFO0a, which has no such bit).

V.90 leaves the choice of the upstream symbol rate to the caller (Table 10
bits 34:36: "consistent with information in INFO1d"); nothing obliges it
to take the one INFO1d projects highest. `test/api/test_phase2.c` reads it
after a V.90 and a V.92 call between two of the library's modems, checks
INFO1d against the projection made again from the probing, and, built
with `-DP2D_3429_TILT_DB10=-1000 -DP2D_3429_FORCE=1` (make check builds
it so as well, in `BUILD/force`), that 3429 is the one highest and that
our caller takes it.

## The host's line events

Added in 0.8.0 (the jitter gap/slip API; its shape agreed with nsdiald's
owner, D-F5). A host with a jitter buffer tells the modem where it played
fill and where it inserted or dropped a frame. What the receivers do with
it, and why a wrong report costs nothing, is in
[line-interface.md](line-interface.md#the-hosts-line-events).

A position is a sample of the modem's own count of received samples:
every sample given to `v90m_process_*` since `v90m_create`, `v90m_init` or
`v90m_reset` counts one, the first is 0. It is 32 bits and wraps after 6.2
days; positions are taken modulo 2^32.

| | |
|---|---|
| `int v90m_line_gap(v90m_t *m, uint32_t first_sample, uint32_t n)` | samples `first_sample` to `first_sample + n - 1` are the host's fill (a lost or late frame played as zeros or comfort noise in its own slot: the count does not move). `n` 1 to `V90M_LINE_GAP_MAX` (8000); `first_sample` within 8000 samples of the count now, either way. Call it before giving the fill |
| `int v90m_line_slip(v90m_t *m, int32_t delta, uint32_t at_sample)` | the host's own whole slip: `delta > 0` samples inserted (the stream later from there), `< 0` dropped (they never reach the modem). `at_sample`: for an insertion the first sample inserted, for a drop the first sample given after the dropped ones; the call may come before or after them. `1 <= abs(delta) <= V90M_LINE_SLIP_MAX` (480, a 60 ms frame); `at_sample` within 8000 samples of the count now, either way |
| `int v90m_line_hint(v90m_t *m, int32_t approx_delta, uint32_t at_sample)` | advice from a host that cannot tell exactly (an ATA's report, seconds late): a step of about `approx_delta` samples, signed as `delta`, near `at_sample`; `approx_delta` 0: the alignment was lost there by an unknown amount (a jitter buffer's resync). `abs(approx_delta) <= 480`; `at_sample` from 40000 samples (5 s) before the count now to 8000 after |

Each returns `V90M_OK` (taken, and counted), `V90M_EINVAL` (`m` NULL, or a
value out of range; checked first), or `V90M_ESTATE` (no user data
moving: before data mode, in a training, retrain or rate renegotiation,
after the end; nothing done, nothing counted). A slip reported after the
fact may meet the receiver already retraining for it: `V90M_ESTATE`, which
is fine. Safe from a callback: they only record. `V90M_OK` is the report
taken, not acted on: since 0.9.0 the V.90 / V.92 calling PCM downstream
acts on a slip report, but not with its budget of reports spent, with one
ahead still waiting, out of decision directed operation, or past 960
samples of shift not yet confirmed (two of the largest in one hold), and a shift it
acts on may be undone by its own check; none of this is returned or
counted (a new return code would turn reports hosts take as `V90M_OK`
into errors, and `v90m_status`'s next members are the link supervisor's).
See [line-interface.md](line-interface.md#the-hosts-line-events).

`v90m_status.line` (`v90m_line_events`) counts the reports taken since
the modem was made or reset: `gaps_host`, `slips_host`, `hints`.

What 0.8.0 does with them:

- **Gap**: the V.90 and V.92 calling receiver (the PCM downstream) takes
  the span as fill where its signal is at least 15 dB under the data's
  level (alone, its fill watch needs 18 dB) and holds across it, as for a
  hole it finds itself. Answering, and in the other calling modulations,
  the receivers ride a fill out by themselves
  ([limits.md](limits.md), "A packet bearer's faults"): the report is
  counted.
- **Slip, hint**: counted. The receivers come back in step by their own
  watches, as without the call; re-alignment in place at the host's figure
  waits for the receivers' slip hooks (line E9 to E11, not in 0.8.0).

`test/api/test_line_events.c` checks every bound and state, the gap held
with the receiver's own fill watch at work and forced off, and that a call
with false and true slip and hint reports is the same call, sample for
sample, as one without them.

## The link supervisor's decision records

Added in 0.9.0, stage 1 of the link supervisor (issue #23, #24). Every
decision the modem takes about the line is recorded: which rule fired,
what it did and why, and the line as measured then (the last 10 ms
measurement). The decisions are the modem's own, as before; nothing here
changes them. Stage 2 adds the supervisor's own judgement alongside, as
records with `shadow` 1.

`int v90m_get_decision(v90m_t *m, v90m_decision *d, size_t size)` takes
the oldest record not yet read. It returns the library's
`sizeof(v90m_decision)`, versioned by size as `v90m_get_status` is (pass
`sizeof(v90m_decision)` as your program knows it); `V90M_ESTATE` when none
is waiting; `V90M_EINVAL` for a NULL `m` or `d` or a `size` under
`sizeof(size_t)`. Four are kept: read them after each block, or at each
`V90M_EV_DECISION` (with `V90M_OPT_DECISION_EVENTS`, as for
`V90M_EV_NEGOTIATION`: a host that does not ask never meets the event). When a fifth comes the oldest is dropped, and `seq`
(which counts every decision of the call from 1) shows the gap.
`v90m_reset` clears them. Safe from a callback.

| member | |
|---|---|
| `seq` | the decision's number this call, from 1 |
| `ms` | data mode this call, ms, at the end of the block it came in (it stands still in a renegotiation or retrain) |
| `modulation` | the connection's |
| `rule` | `v90m_rule`, the branch taken (`V90M_RULE_*`, only ever appended to): `v90m_rule_name` (below) |
| `action` | `v90m_action`: `V90M_ACT_NONE` (nothing: a request refused, an up-step our own measure turned down), `_RENEG_SAME`, `_RATE_DOWN`, `_RETRAIN`, `_RATE_UP`, `_GIVE_UP`; `_COAST` and `_REPAIR` come with stage 3 |
| `cause` | `v90m_cause`, with 0.9.0's `V90M_CAUSE_B1` (a B1 undecodable) and `V90M_CAUSE_RATE_UP` (room for a higher rate), which only records carry: `v90m_get_restarts` reports what it did |
| `shadow` | 0: the modem acted (every stage 1 record) |
| `rx_bps`, `tx_bps` | the rates in force as it was taken |
| `rx_bps_to` | the receive rate (or ceiling) asked for; 0 the same, or none |
| `snr_db10`, `avg_db10` | our receiver's signal to error now, and its mean (what the rate drop reads), 0.1 dB |
| `margin_db10` | the mean over where the rate in force is given up: below 0 the rate is failing |
| `fit_bps` | the rate the mean supports, with 3 dB in hand |
| `step_db10` | the mean a second before less now (6 dB or more: `V90M_EVID_STEP`) |
| `best_db10` | the call's best mean, from 20 s into each data mode |
| `level_db10` | the signal out of the equaliser against its nominal |
| `below_best_s` | seconds in a row 6 dB or more under the best, the rate failing |
| `since_hole_ms` | since the signal was last gone (a bearer's fill); -1 none |
| `evid` | `V90M_EVID_*`: `STEP`, `LEVEL` (3 dB from the data mode's own), `COLLAPSE` (the error 12 dB over the limit), `DEAD`, `LOST`, `HOLE` (within a second), `HOST_GAP`, `HOST_SLIP` (the host's reports within a second), `FRAMES` (the frame watch's suspicion), `B1_BAD` |
| `echo_move` | stage 2: the echo search's verdict; 0 |
| `link` | the host's last `v90m_link_report`; `link.size` 0: none yet (`v90m_link_counts` ends with a `reserved0`, as `v90m_echo` does) |

A figure the modulation in force does not measure reads `V90M_NA`
(-32768): the V.90 / V.92 caller has its watch's margin and the SNR only,
V.32bis no fit or level, the others (V.22bis, HST) none. Records come from
V.34 (either role), the answering V.90 / V.92 modem's V.34 upstream, the
V.90 / V.92 caller's downstream, V.32bis, x2's server, V.22bis (calling)
and HST. A decision taken before the connection's modulation is known (a
first start-up's) is not recorded.

The rules (`V90M_RULE_*`, appended to only; `v90m_rule_name`):

| rule | where | |
|---|---|---|
| `resync` | V.34's error watch | our renegotiation at the same rates first |
| `resync_bypass`, `resync_f19` | ... | again, where the rules drop: a slip's run, an unbroken run |
| `slow_frames`, `frames` | ... the frame watch | the same rates: the frames out of step |
| `drop` | ... | the resyncs spent: a lower rate (a retrain with none) |
| `b1_ours_step`, `b1_far_retrain`, `b1_fail` | ... B1 undecodable | in our renegotiation a step under it; in the far end's or an up-step's a retrain; at a start-up the end |
| `dead`, `lost` | ... | nothing received: retrain; the signal gone: the end |
| `host_slip`, `host_slip_bypass`, `host_slip_refused` | ... the host's slip report | the resync it brings sooner; refused (a relapse, the budget) |
| `up_step`, `far_restore`, `up_refused` | ... | a higher rate; the far end's renegotiation after our drop restores the ceiling; an up-step our measure turned down |
| `v90a_level`, `v90a_collapse`, `v90a_regrace`, `v90a_spent`, `v90a_noise`, `v90a_up` | the V.90 / V.92 caller's watch | retrain (level moved, collapse, soon again), the retrains spent, a renegotiation down (noise), up again |
| `v32_drop`, `v32_up`, `v32_retrain`, `v32_give_up` | V.32bis's policy | |
| `x2_b1`, `x2_frames`, `x2_lost`, `x2_deaf` | x2's server | its retrains, or the end |
| `v22_no_sync`, `v22_no_answer`, `v22_lost` | V.22bis, calling | its retrains |
| `hst_ask` | HST | a rate change or retrain asked of the far end |

`int v90m_link_report(v90m_t *m, const v90m_link_counts *c)`: the host's
error-control counters, for the records (and later the supervisor's
judgement), from V.42 or MNP, the library's own `v90m_ec` or another:
`peer_busy` (the far end cannot take our data now), I frames sent and
sent again, REJs sent and received, frames with a bad FCS, T401 expiries;
totals since the link came up. Versioned by `c->size` as above (members
past it read 0). Report once a block, or on a change; the modem keeps the
last, and acts on none of it. `V90M_OK`, or `V90M_EINVAL`. Safe from a
callback. `v90m-replay` reports its own endpoint's every 10 ms and prints
each record (a "decision" line).

`test/api/test_decision.c` shows them: a V.34 call whose noise rises 20 dB
(the resync, the step its B1 brings, the up-step when the noise falls
again), a V.32bis call (its policy's drop and raise), the link counts, the
four kept and the gap after them, a smaller size's prefix.

## Control calls

| | |
|---|---|
| `int v90m_retrain(v90m_t *m)` | ask for a retrain. Answering: in data mode of V.92, V.90, V.34, V.32bis, HST (holding the fast channel our short training; holding the back channel our MNP attention 0x2R at the rate in force, the far modem's training answering it; not during a reversal, a rate change or retrain) (x2, K56flex: `V90M_ESTATE`; a K56flex client's own retrain is followed, see [answering.md](answering.md)); answering V.92, V.90 (and V.34 after a V.90 Phase 2): `V90M_ESTATE` when three have run without a minute of data mode between them; answering V.34: when four have run without data mode between them. Calling: once connected in V.22bis at 2400 bit/s, V.32bis, V.34, V.90, V.92. `V90M_OK`, or `V90M_ESTATE` (none of those, or one under way). Calling V.90 / V.92: 70 ms of silence and Tone A, Phase 2 to data mode again (some 7 to 11 s); also during a rate renegotiation; `V90M_ESTATE` when one is under way or three have run without a minute of data mode between them. Either role: a retrain that fails, or one more due past that limit (the far end's, or one the receiver needs; never `v90m_retrain`'s), ends the call with `V90M_END_RETRAIN_FAILED` (the receiver's after a cleardown, V.90 9.7 / V.92 9.11) |
| `int v90m_renegotiate(v90m_t *m)` | (0.9.0) ask for a rate renegotiation at the limits as they are: some 0.5 s without data, where a retrain takes 8. It begins both ends' frames again, as for a far receiver that has lost its place in ours and decodes nothing right while it stays locked. V.34 (11.6) and V.32bis (8.1, up to the highest rate both ends have), either role; answering V.90 (its V.34 upstream, 9.6.1.1) and V.92 (its PCM upstream); calling V.90 and V.92 (9.6.2.1, 9.8.2.1: the downstream designed anew on the line as it is) and x2. Counted in `v90m_get_restarts` as `V90M_CAUSE_HOST`, unless the far end's renegotiation began first. `V90M_OK`, `V90M_ESTATE` (another modulation, not in data mode, or one under way), or `V90M_EINVAL` for a NULL `m`. Safe from a callback |
| `int v90m_cleardown(v90m_t *m)` | hang up, telling the far modem where the modulation has a way to (V.90 9.7, V.92 9.11, V.34 11.7, either role): `V90M_OK` when that has begun (`V90M_EV_ENDED` follows within a fraction of a second; V.92 answering: the cleardown is a rate sequence (CPd) with data rate 0, drn = 0, and a caller that does not acknowledge it is given up to 3.5 s); `V90M_ESTATE` when there is nothing to send (V.21, V.22, V.22bis, V.32bis, Bell, or not in data mode): just stop calling `v90m_process_*`. HST (answering; the host has released its endpoint, `v90m_ec_release`, and waited for `v90m_ec_tx_busy` 0 first): the host's bits 30 ms more holding the fast channel, 200 ms holding the back one, so that MNP's LD reaches the far modem, then both carriers stop and the call ends (`V90M_END_CLEARDOWN_OURS`); `V90M_OK`. x2 and K56flex (answering, in data mode or a rate change): `V90M_OK`, and the call ends at once with nothing sent |
| `int v90m_v23_rts(v90m_t *m, int on)` | V.23 half duplex (`V90M_OPT_V23_HALF`) in data mode: request to send, 1 on, 0 off (V.24's circuit 105); see "V.23". `V90M_OK`; `V90M_ESTATE` when the call is not (yet, or any more) a half-duplex V.23 one in data mode; `V90M_EINVAL` for a NULL `m` |
| `int v90m_v23_turn(const v90m_t *m)` | ... and where the turn is: `V90M_V23_QUIET` 0 (no carrier either way), `V90M_V23_SENDING` 1 (our carrier is up: its mark before or after the data, or the data), `V90M_V23_RECEIVING` 2 (the far carrier is heard and our receiver is live); `V90M_ESTATE` as for `v90m_v23_rts`, `V90M_EINVAL` for a NULL `m` |

## V.23

`V90M_MOD_V23` (not in the defaults) is V.23 of 1988: a forward channel of
1200 bit/s (mark 1300 Hz, space 2100 Hz) or, in mode 1, 600 bit/s (mark
1300 Hz, space 1700 Hz), and a backward channel of 75 bit/s (mark 390 Hz,
space 450 Hz). Characters are start-stop on the line, 8 data bits and one
stop bit; a Minitel's 7 bits with even parity cross unchanged, the parity
as the top bit. There is no error control (V.23 calls are not offered to
V.42 in the tests; V.23 half duplex cannot carry it) and
no retrain, renegotiation or cleardown signal.

Three ways to use the line, chosen alike at both ends:

| | `tx_bps` / `rx_bps` answering | calling |
|---|---|---|
| asymmetric, the default (Prestel, Minitel) | 1200 / 75 | 75 / 1200 |
| asymmetric, `V90M_OPT_V23_CALLER_FWD` | 75 / 1200 | 1200 / 75 |
| half duplex, `V90M_OPT_V23_HALF` | 1200 / 1200 | 1200 / 1200 |

Mode 1 (600 in place of 1200 above) is chosen by the rate ceiling of the
forward channel's direction at 1..1199: `max_down_bps` when we send it,
`max_up_bps` when we receive it, the lower of the two in half duplex. V.23
has no way to agree it, and a mismatch is not seen: one end in mode 1 and
the other in mode 2 connect (the marks are the same 1300 Hz) and the
forward channel's characters come out wrong. Both ends must be set alike.

**In practice.** V.23 for a caller without V.8 (a Minitel, a Prestel
terminal) is practical only on a port where V.23 is the only legacy
modulation offered (`V90M_MOD_V22` and `V90M_MOD_V21` off): with them on,
V.23 comes only after their waits, 28 to 30 s after the answer tone, and a
terminal will rarely wait that long. On Netstalgia's lines (SIP and ATAs,
round trips of 60 ms and more), V.23 half duplex should have `echo_delay`
set to the line's round trip in samples: the clamp and the answering end's
deferral then cover it, where without it two ends that ask at once
collide from a one-way delay of about 50 ms.

**The start.** The answering end raises its carrier at mark as soon as
V.23 is chosen (after JM and CJ, or after its answer tone with no CM); the
calling end stays silent until that carrier has held mark for 450 ms
(circuit 109's 300 to 700 ms during call establishment, Table 3/V.23), then
raises its own; each is in data mode once the other's mark has held 200 ms
more (`V90M_EV_CONNECTED`); an answering end that receives the forward
channel (`V90M_OPT_V23_CALLER_FWD`) waits for 750 ms of it, longer than the
1300 Hz burst of a V.25 calling tone (0.5 to 0.7 s). The answer tone
(2100 Hz) is mode 2's space, and a tone between mark and space (V.21's
1650 Hz) is not counted as mark either. A received carrier is believed
once it is above the detector's on threshold (about -46 dBm0, V.23 8.4
asking for on above -43 dBm and off below -48 dBm; in half duplex also 6
dB over the line's own level, learnt while no carrier is there) for 10 ms
and at mark for 10 ms; it is gone after 10 ms under the off threshold (3
dB lower) or 6 dB under its own loudest when it has brought no character
for 500 ms (a step down in a data carrier's level keeps it: tested at 8 dB
in continuous text, both ways of using the line). In asymmetric data mode the far
carrier gone 400 ms ends the call (`V90M_END_LOST`).

**Half duplex** is in data mode at once, but `CONNECTED` only once the far
end has been heard: at once after V.8, else once one carrier has brought
two characters (one decoded from noise or speech is not enough). To
send, set `v90m_v23_rts(m, 1)`: once the line has been quiet (nothing over
the detector's threshold for 2 ms) for the quiet wait, our carrier comes
up at mark for 30 ms (circuit 105 to 106, 20 to 40 ms, Table 3/V.23), then
getbit is called for each bit until `v90m_v23_rts(m, 0)`. Drop it once the
last stop bit has been taken (with `v90m_async_*`: when
`v90m_async_tx_pending` reads 0); bits asked for after that are not sent.
After it, 20 ms more of mark (a request in them resumes the turn), the
carrier fades out over 20 ms (V.23 has no turn-off tone), and our receiver
is held at mark for the clamp: 150 ms (V.23 8.5 i), or `echo_delay` and 40
ms when `echo_delay`, taken here as the round trip to the far end, is
longer. The quiet wait is the clamp at the calling end; the answering end
defers by `echo_delay` and 50 ms more, so that two ends that ask at once
do not both start, and a far end's first characters come after our clamp.

| measured (`test_v23call`, echo 6 dB down) | `echo_delay` not given | given |
|---|---|---|
| a round trip of 40 to 200 ms: turns whole, own echo read back | 6 of 6, none | 6 of 6, none |
| both ends asking at once, one-way delay 0 to 30 ms | the calling end first, both whole | the same |
| ... 50 and 100 ms | they collide | the calling end first, both whole |

A call without V.8 that took half duplex as a fallback (V.21's or V.22's
wait over) starts no turn of ours before the far end has been heard. A
turn that waits 10 s for a quiet line while no far carrier is believed
ends the call (`V90M_END_LOST`); the far end's own turn, however long (an
1800-octet page, tested), is waited out. Never heard, 60 s from the start
of half duplex ends the call (`V90M_END_FAILED`), whatever came and went
in them (a calling tone repeated, tested); once heard, a quiet
line never ends it (tested: 70 s).
`v90m_v23_turn` tells where the turn is. The turnaround (the waits'
roles, the preamble, the hang, the fade) follows BinModem
(`crates/datapump/src/bell202.rs` and `v23.rs`, by ArcLamp, taken with the
author's permission); the clamp, the waits' lengths, the line level and
the time limits are this library's.

## Start-stop characters (V.14 basic)

Characters (1 start, 8 data LSB first, 1 stop, mark idle) on the bit pump
of a connected modem, without error control: pass `v90m_async_getbit` and
`v90m_async_putbit` as the modem's `getbit` / `putbit` with the object as
`user`. Fixed 512-octet queues each way; a character received with the
receive queue full is dropped and not counted.

| | |
|---|---|
| `v90m_async_t *v90m_async_create(int *err)` | NULL on failure, `*err` as for `v90m_create` |
| `size_t v90m_async_mem_size(void)` | |
| `v90m_async_t *v90m_async_init(void *mem, size_t len, int *err)` | `*err` as for `v90m_init` |
| `void v90m_async_reset(v90m_async_t *a)` | |
| `void v90m_async_destroy(v90m_async_t *a)` | NULL is fine |
| `int v90m_async_getbit(void *a)`, `void v90m_async_putbit(void *a, int bit)` | the bit pump |
| `size_t v90m_async_write(v90m_async_t *a, const uint8_t *buf, size_t n)` | octets accepted |
| `size_t v90m_async_read(v90m_async_t *a, uint8_t *buf, size_t max)` | octets delivered |
| `size_t v90m_async_tx_pending(const v90m_async_t *a)` | queued or being sent |
| `unsigned long v90m_async_frame_errors(const v90m_async_t *a)` | |

## V.42 error control (LAPM, MNP)

One endpoint, on the bit pump of a connected modem: feed it the modem's
bits (`v90m_ec_tx_bit` from getbit, `v90m_ec_rx_bit` from putbit), tick it
every millisecond, and move user octets with write / read. With V.42bis or
V.44 compression when both ends agree; falls back to start-stop (no error
control) when the far end has no V.42 and fallback is on. Answering, with
`mnp.enable` 1 (added in 0.7.0), a caller's MNP LR (start-stop or HDLC)
leads to MNP (V.42 Annex A); an ODP still leads to LAPM. How to use it: [error-control.md](error-control.md).

### `v90m_ec_cfg`

| field | |
|---|---|
| `originator` | 1 = the calling end, 0 = the answering end |
| `detect` | run the detection phase (V.42 7.2.1), 0..1 |
| `fallback` | when detection fails: 1 = start-stop, 0 = disconnect |
| `t400_ms` | detection phase timer, >= 0; 0 = the default, 750 |
| `establish_ms` | answerer: give up when no SABME comes this long after detection, >= 0; 0 = never |
| `comp_policy` | `V90M_COMP_AUTO` (0) / `V90M_COMP_ALWAYS` (1) / `V90M_COMP_NEVER` (2) for our encoder |
| `lapm.use_xid` | originator: negotiate with XID before SABME, 0..1 |
| `lapm.k_tx`, `lapm.k_rx` | window, 1..32 (`k_tx`), 1..127 (`k_rx`) |
| `lapm.n401_tx`, `lapm.n401_rx` | information field, octets, 1..256 |
| `lapm.fcs32` | 0..1 |
| `lapm.v42bis_tx`, `lapm.v42bis_rx` | V.42bis wanted, our send / receive direction, 0..1 |
| `lapm.v42bis_p1`, `lapm.v42bis_p2` | codewords 512..2048, string length 6..250 |
| `lapm.v44_tx`, `lapm.v44_rx` | V.44 wanted (preferred over V.42bis), 0..1 |
| `lapm.v44_p1_tx`, `lapm.v44_p1_rx` | V.44 codewords, 256..2048 |
| `lapm.v44_p2_tx`, `lapm.v44_p2_rx` | V.44 string length, 32..255 |
| `lapm.v44_p3_tx`, `lapm.v44_p3_rx` | V.44 history, octets, 512..8192 (0.8.0; 4096 before): what we offer, 4096 by default. Answering a caller's XID, its offer is taken up to 8192 when this is 4096 or more (owner D-F4), up to this value when it is set lower |
| `lapm.t401_ms`, `lapm.t403_ms`, `lapm.n400` | `t401_ms` >= 1; `t403_ms` >= 0, 0 = off; `n400` >= 1 |
| `mnp.enable` | (appended in 0.7.0, as the whole `mnp` struct) answering: MNP on, 0..1; default 0, MNP off: the endpoint is 0.6's. An originator's endpoint has MNP off |
| `mnp.k` | window offered, LTs, 1..8; default 8 |
| `mnp.n401` | information field offered, octets, 1..256; default 64. 256 needs `mnp.opt` bit 0 (value 1) set, else `V90M_EINVAL`. With bit 0 agreed by both LRs the link runs at 256 both ways whatever `n401` says; `n401` is then only our LR's parameter 4 (V.42 A.6.4.1.8) |
| `mnp.opt` | LR parameter 8 offered (its bitmap), 0..3; default 2 (fixed-field LT and LA, no 256-octet LTs). Bit 0 (value 1) agreed by both: N401 256 both ways |
| `mnp.framing` | the highest framing mode offered or accepted, 2 (start-stop) .. 3 (HDLC); default 3 |
| `mnp.t401_min_ms` | the floor of the T401 computed from the rates (`v90m_ec_set_rates`), 500..60000; default 1500 |
| `mnp.n400` | retransmissions, 1..255; default 12 |

A value outside these ranges, or `mnp.n401` 256 without `mnp.opt` bit 0,
is `V90M_EINVAL` from create, init and reset. `v90m_ec_cfg` grew in 0.7.0
(`mnp`, appended): rebuild against the new header.

### Functions

| | |
|---|---|
| `void v90m_ec_cfg_default(v90m_ec_cfg *cfg, int originator)` | |
| `v90m_ec_t *v90m_ec_create(const v90m_ec_cfg *cfg, int *err)` | NULL on failure, `*err` as for `v90m_create` (`V90M_EINVAL` for a value outside the ranges above) |
| `size_t v90m_ec_mem_size(void)` | |
| `v90m_ec_t *v90m_ec_init(void *mem, size_t len, const v90m_ec_cfg *cfg, int *err)` | `*err` as for `v90m_init` |
| `int v90m_ec_reset(v90m_ec_t *e, const v90m_ec_cfg *cfg)` | `V90M_OK`, or `V90M_EINVAL` for e or cfg NULL or a value outside the ranges, the endpoint left as it was |
| `void v90m_ec_destroy(v90m_ec_t *e)` | NULL is fine |
| `int v90m_ec_tx_bit(v90m_ec_t *e)` | from the modem's getbit |
| `void v90m_ec_rx_bit(v90m_ec_t *e, int bit)` | from the modem's putbit |
| `void v90m_ec_tick(v90m_ec_t *e, unsigned ms)` | timers |
| `void v90m_ec_line_stopped(v90m_ec_t *e)` | on `V90M_EV_DATA_STOPPED`: the falling edge of `v90m_state.moving` (1 to 0), within the sample it happens (from the event callback, or a `v90m_get_state` after each sample). Notes the frame in flight and begins no new frame until the line is back. Optional |
| `void v90m_ec_line_restored(v90m_ec_t *e)` | on `V90M_EV_DATA_MOVING`: the rising edge of `moving` (0 to 1), within the sample it happens. After `v90m_ec_line_stopped`: aborts the frame the stop cut if it is still going, and opens the next frame with two whole flags; in any case LAPM polls when frames are unacknowledged |
| `int v90m_ec_link_hst(v90m_ec_t *e, v90m_t *m)` | (added in 0.7.0) HST (`V90M_MOD_HST`): tie the endpoint to the answering modem m, before m decides whether to offer HST (the end of ANSam): link before the first sample. Linked, the endpoint follows m's decision: it holds T400 until m has connected (or ended) on another path, and is then the unlinked endpoint; on an HST call it takes the caller's bits from the start of the line, so an LR sent during our training is kept. `v90m_ec_reset` keeps the link (resetting at `V90M_EV_CONNECTED` is harmless). The link is two-way, and either side ends it: `v90m_destroy` or `v90m_reset` of m; `v90m_ec_destroy`, a reset with `mnp.enable` 0, or a link to another modem of e; a second endpoint linked to m unlinks the first. So either may be destroyed first, and e may serve a new modem per call: link again after `v90m_create` or `v90m_reset`, before the first sample. Linking starts e's call afresh, as `v90m_ec_reset` with its configuration does, so linking again between calls without a reset is enough. `V90M_OK`; `V90M_EINVAL` for e or m NULL, e with `mnp.enable` 0 or an originator, or m calling; `V90M_ESTATE` once m has decided. For either in memory of the caller's: its destroy (which frees nothing) still ends the link; call it before that memory is reused |
| `int v90m_ec_set_rates(v90m_ec_t *e, int tx_bps, int rx_bps)` | the line's rates (`v90m_state.tx_bps`, `rx_bps`), each > 0: after `v90m_ec_reset` at `V90M_EV_CONNECTED` (a reset forgets them) and at each `V90M_EV_RATES`. MNP computes T401 and T404 from them (2400 bit/s until given); LAPM's timers are the configured ones. `V90M_OK`, or `V90M_EINVAL` (e NULL, a rate <= 0), nothing changed |
| `size_t v90m_ec_write(v90m_ec_t *e, const uint8_t *data, size_t len)` | |
| `size_t v90m_ec_write_space(const v90m_ec_t *e)` | |
| `size_t v90m_ec_read(v90m_ec_t *e, uint8_t *data, size_t max)` | |
| `size_t v90m_ec_read_avail(const v90m_ec_t *e)` | |
| `int v90m_ec_tx_idle(const v90m_ec_t *e)` | everything written was acknowledged |
| `int v90m_ec_tx_busy(const v90m_ec_t *e)` | a frame is still leaving the transmitter (MNP: an LD owed too, either framing) |
| `void v90m_ec_release(v90m_ec_t *e)` | orderly: DISC, wait for UA. MNP: LD 255, `V90M_EC_DISCONNECTED` at once (wait for `v90m_ec_tx_busy` 0 before stopping the line) |
| `void v90m_ec_abort(v90m_ec_t *e)` | the line is gone: stop without a word, in every state; `v90m_ec_state` is `V90M_EC_DISCONNECTED` (reason `V90M_EC_R_LOCAL`) on return |
| `int v90m_ec_send_break(v90m_ec_t *e, int opt, int len10ms)` | V.42 12.3.1; `V90M_OK` when the break is on its way; `V90M_EINVAL` for an `opt` other than the three `V90M_BRK_*`; `V90M_ESTATE` when error control is not up (`V90M_EC_CONNECTED`) or a break of ours is still pending, or on an HST call with its profile agreed |
| `int v90m_ec_get_break(v90m_ec_t *e, int *opt, int *len10ms)` | 1 with `*opt` and `*len10ms` when a break came (in its place among the octets read), else 0 |
| `int v90m_ec_state(const v90m_ec_t *e)` | `V90M_EC_DETECT` ... |
| `void v90m_ec_get_status(const v90m_ec_t *e, v90m_ec_status *st)` | |
| `int v90m_ec_get_hst_info(const v90m_ec_t *e, v90m_hst_info *info)` | (added in 0.8.0) How this call's HST was agreed: `via` `V90M_HST_VIA_NONE` (none yet, or not HST: every value -1, `trigger` `V90M_HST_BY_NONE`), `V90M_HST_VIA_LR` (the caller's LR with 0xC0) or `V90M_HST_VIA_XID` (`V90M_OPT_HST_XID`: the USR "HST" set in the V.42 XID); `their_flags`, `their_rates`, `their_f1`, the caller's 0xC0 flags and rates and 0xF1, and `our_flags`, `our_rates`, `our_f1`, ours (-1 absent; 0xF1 only on the XID path); `trigger`, on the XID path, `V90M_HST_BY_DM` (the caller's DM) or `V90M_HST_BY_CARRIER` (its carrier lost: the DM lost). Flags: bit 0 HST, bit 3 the back channel at 300; rates: bit n is 2400n bit/s. At any time. `V90M_OK`, or `V90M_EINVAL` for e or info NULL |

Break options: `V90M_BRK_NONDESTRUCTIVE_INSEQ` (0x00),
`V90M_BRK_NONDESTRUCTIVE_EXPEDITED` (0x40), `V90M_BRK_DESTRUCTIVE_EXPEDITED`
(0xC0); `len10ms` is the length in 10 ms units.

### Enums

- States: `V90M_EC_DETECT` (0), `V90M_EC_ESTABLISH`, `V90M_EC_CONNECTED`,
  `V90M_EC_ASYNC`, `V90M_EC_RELEASING`, `V90M_EC_DISCONNECTED`.
- Why an endpoint is `V90M_EC_DISCONNECTED` (`v90m_ec_status.reason`):
  `V90M_EC_R_NONE` (0), `V90M_EC_R_LOCAL`, `V90M_EC_R_PEER_DISC`,
  `V90M_EC_R_PEER_DM`, `V90M_EC_R_N400`, `V90M_EC_R_PROTOCOL`,
  `V90M_EC_R_NEGOTIATION`, `V90M_EC_R_NO_EC` (16), `V90M_EC_R_COMPRESSION`,
  `V90M_EC_R_NO_SABME`.
- Compression: `V90M_EC_COMP_NONE` (0), `V90M_EC_COMP_V42BIS`,
  `V90M_EC_COMP_V44`.
- The protocol the answerer's detection chose (`v90m_ec_status.protocol`,
  added in 0.7.0): `V90M_EC_PROTO_NONE` (0, not yet), `V90M_EC_PROTO_LAPM`,
  `V90M_EC_PROTO_MNP`, `V90M_EC_PROTO_ASYNC` (start-stop, no error
  control).

### `v90m_ec_status`

| field | |
|---|---|
| `state`, `reason` | as above |
| `k_tx`, `k_rx`, `n401_tx`, `n401_rx` | |
| `comp_alg` | `V90M_EC_COMP_*`, agreed |
| `comp_tx`, `comp_rx` | agreed, per direction |
| `enc_on`, `dec_on` | our encoder / decoder in use now |
| `alg_on` | `V90M_EC_COMP_*` of the encoder / decoder in use |
| `comp_n2`, `comp_n7`, `v44_n2_tx` ... `v44_n8_rx` | compression parameters |
| `fcs32` | |
| `tx_queued`, `rx_avail`, `unacked` | |
| `rx_frames`, `rx_frames_bad`, `tx_i`, `tx_i_retx`, `rx_i`, `rx_i_dropped`, `tx_rej`, `rx_rej`, `t401_expiries`, `violations` | counters |
| `comp_in`, `comp_out`, `decomp_in`, `decomp_out` | compression counters |
| `async_overruns`, `async_framing` | start-stop fallback counters |
| `protocol` | (appended in 0.7.0, as every field below) `V90M_EC_PROTO_*` |
| `mnp_framing`, `mnp_opt`, `mnp_streamlined` | MNP: framing mode 2 or 3, parameter 8 agreed, the HST (streamlined) layout |
| `hst`, `hst_rates`, `hst_back300` | the HST profile agreed (an HST call whose caller's 0xC0 has bit 0 and a rate in common): 1; the rate mask (bit n: 2400n bit/s); the 300 bit/s back channel |
| `attn_tx`, `attn_rx` | MNP: the type of the last LN sent, received (on an HST call the channel's attention codes: 0x1R a reversal, 0x2R a retrain, 0x3R a change by marks, R the rate code) |
| `rx_unknown`, `rx_unknown_id` | MNP: valid frames of an unknown type; the first octet of the last of them |
| `peer_ld_reason` | MNP: the reason in the far end's LD, 0 none |
| `peer_busy` | (0.9.0) the far end cannot take our data now: LAPM's RNR (8.4.7), MNP's credit 0. Its `t401_expiries` meanwhile are no sign of a line in trouble |

`v90m_ec_status` grew in 0.7.0 (the fields from `protocol` on,
appended): rebuild against the new header.
