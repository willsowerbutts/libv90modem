# Changelog

What each version of libv90modem changes for a program that uses it. The
API is not stable before 1.0: a 0.x version may change it, and every
change is listed here. Rebuild against the new header with every version;
`V90M_MEM_SIZE` and the configuration struct have changed in most.

"Simulation and own answerer only" means: tried against simulated lines and
this library's own answering modem, never against a real modem or server.

## Unreleased (0.9.0)

### Added, either role: the echo cancellers' report (the link supervisor's stage 1)

`v90m_get_echo`, and `v90m_echo echo` appended to `v90m_status` after
`rx_sym_rate` (issue #23, stage 1, #24): where each echo canceller has put
the echo of what we send, and its model's loss. An echo a jitter buffer
moved out of its canceller's window shows as a model that fades and an SNR
that falls; nothing before said so. Live in V.34 data mode and rate
renegotiations, either role (the near and far cancellers, and the power
into them and left after them), and for the answering V.90 / V.92 modem's
V.34 upstream (its near canceller alone); `valid` 0 and every figure -1
otherwise (docs/api.md "The echo cancellers"). From Will Sowerbutts's
voip-fixes (f25d359), the internal report 0.8.0 took (`v34dx_echo`) made
public. `v90m_get_echo` is versioned by size as `v90m_get_phase2` is (a
`size` first, and a `reserved0` last so that the struct ends on its
alignment: nothing appended later can hide in padding, as #40 found for
`v90m_phase2_t`). `v90m_status` grows from 360 to 408 octets on x86-64
(356 to 400 on 32-bit ARM); `v90m_mem_size()` is unchanged, and nothing
the modem sends changes. `test_getters_compat`: V.34 at both ends and V.90's answerer,
with a hybrid behind the caller (the answerer's near canceller at 330
samples, its loss 21.6 dB) and without (no model: peak and loss -1); V.92's
PCM upstream and the V.90 / V.92 caller none; none before data mode; a
smaller size's prefix, a larger one's rest zeroed.
Simulation and own answerer only.

### Added, either role: the decision records (the link supervisor's stage 1)

`v90m_get_decision` and `V90M_EV_DECISION` (#24): every decision the
modem takes about the line, recorded with the rule that fired (one of 35,
`v90m_rule`: the V.34 error watch's resync, its bypasses and drop,
the B1 rules, the frame watch, the host's slip report taken or refused,
the up-step and its refusal, the far end's restore; the V.90 / V.92
caller's watch; V.32bis's policy; x2's server; V.22bis's and HST's
retrains), what it did (`v90m_action`), why (`v90m_cause`, with
`V90M_CAUSE_B1` and `V90M_CAUSE_RATE_UP` appended for records only), the
rates, and the line as measured then: the supervisor's measurements (the
SNR, its mean, the margin, fit, step, the call's best, level, the run of
time under the best, the last hole, and `V90M_EVID_*` evidence). The
0.8.x logs said "too many receive errors"; a record says "resync,
reneg_same (rx_errors), margin -3.1 dB, step 8.2 dB, evidence step".
Each engine keeps a note of its last decision (8 octets) that the API
reads at the end of each block; four records are kept (`seq` shows a gap),
and the event, when asked for, comes at the end of the block the decision
came in, one a record.
`v90m_link_report`: the host's V.42 or MNP counters (peer busy, I frames
sent and again, REJs, bad frames, T401), copied into each record; the
modem acts on none of it. `v90m-replay` reports its endpoint's and prints
a "decision" line a record. Nothing the modem sends changes; the 8 real
call fixtures' traces are unchanged (none reaches a decision).
`test_decision`: a V.34 call whose noise rises 20 dB (resync; the step its
B1 brings, 31200 to 16800; the up-step when it falls again), V.32bis's
drop and raise; one event a record with the option, none without it (the
records the same); the option taken in `.options` and refused in
`.modulations`; the link counts, the four kept and the gap, a smaller
size's prefix.

- The event only with `V90M_OPT_DECISION_EVENTS` (0x2000, in
  `v90m_cfg.options` only: the first option below bit 16, which in
  `.modulations` are the modulations', so there it is `V90M_EINVAL`), as
  0.8.0's `V90M_EV_NEGOTIATION` is with its option: a host that does not ask
  never meets it. Without it, poll `v90m_get_decision` once a block. The
  switches over `v90m_event` in `test_answer_hst` and the k56 and x2 peers'
  bridges name it.
- ABI: `v90m_event` and `v90m_cause` appended to; new `v90m_decision`
  (versioned by size), `v90m_link_counts` (ending in a `reserved0`, so that
  nothing appended later lands in padding), `v90m_action`, `v90m_rule`
  (`V90M_RULE_*`, appended to only).
- Cost: the API's check of the engine's note at the end of each block,
  3100 ARM instructions a second; with the measurements 0.18 % of V.90's
  data mode through the API on ARMv5 (`rig/bench_api`, +57800 of
  32268780).
- Memory: `v90m_mem_size()` grows by 432 more octets (x86-64 107184, 32-bit
  ARM 106872: with the measurements 616 over 0.8.2), within
  `V90M_MEM_SIZE`. `test_api`'s promise of a modem 12000 octets smaller
  than 0.5.0's is 11500 from 0.9.0.

### Added, either role: the supervisor's measurements, every 10 ms (the link supervisor's stage 1)

`modem/sup.c` (internal, #24): every 10 ms while connected, what the
receiver of the modulation in force says of the line, in one form for
every pump (`sup_meas_t`): the SNR now and its mean, the margin over where
the rate is given up, the rate the mean supports, the level, the error
watch's run of bad symbols, the last hole in the signal, and evidence
(a step of 6 dB within a second, the level moved 3 dB, a collapse, a dead
or lost signal, a hole, the host's reports within a second, the frame
watch's suspicion); and over the call, the best mean (from 20 s into each
data mode) and the seconds in a row 6 dB under it with the rate failing
(Will Sowerbutts's long-run watch, voip-fixes b0118df). V.34 either role,
the answering V.90 / V.92 modem's V.34 upstream, x2's and K56flex's
upstream (the shared V.34 receiver, with F20's mean as the one average,
in place of voip-fixes' 1.3 s one), V.32bis either role (its policy's
mean, and the margin from that mean, where the policy's own is from the
error now), and the V.90 / V.92 caller's PCM downstream (its watch's
margin). Each pump's mean is its own: V.34's covers 1024 symbols and
V.32bis's some 160 ms, so the step test reads a little differently by
pump. Nothing reads it yet: the decision records (next) carry a copy,
and stage 2's shadow supervisor will judge on it. Nothing the modem sends
changes. `v90m_mem_size()` grows by 184 octets (x86-64 106568 to
106752, 32-bit ARM 106256 to 106440). `v32_snr_db10` and
`v32_margin_db10` (v32.h): V.32bis's figures for the sup and the caller's
`v90m_stats.snr_db10`, whose table moves there from `orig.c`. Measured
at the end of the host's block once 10 ms or more have passed (a block of
80: every 10 ms), not once a sample, and with `probe_db10`'s results in
32-bit arithmetic (`probe_log2q8_32`, `probe_db10_32`; its 64-bit division
is a library call on ARMv5): they cost 0.17 % of V.90's data mode through
the API on ARMv5 (`rig/bench_api`, one second of data mode, +54700 of
32268780 instructions), where a measurement once a sample in 64-bit
arithmetic cost 0.65 %. The engine benches (`make cost-check`) do not
include the API (`bench_v90` here: 502 fewer a second, 16 ppm). `test_sup`:
none before the call connects; V.34 at both ends, V.90 at both ends,
V.32bis at both ends in data mode; the best from 20 s into data mode; the
noise the answerer hears raised 20 dB, the step seen 250 ms after; the
host's gap and hint as evidence for a second each.
### Added, either role: `v90m_renegotiate` and `v90m_ec_status.peer_busy` (the link supervisor's stage 1)

- `v90m_renegotiate`: a rate renegotiation the host asks for, at the
  limits as they are (#24). V.34 and V.32bis either role, answering V.90
  and V.92, calling V.90, V.92 and x2; some 0.5 s without data where a
  retrain takes 8, and it begins both ends' frames again (a far receiver
  that lost its place in ours, which a transmit slip leaves locked and
  wrong). Counted in `v90m_get_restarts` as `V90M_CAUSE_HOST` (before,
  only `v90m_retrain`'s), unless the far end's renegotiation began first.
  From Will Sowerbutts's voip-fixes (9e5b9f6). `test_reneg`: from either
  end in V.34, V.90, V.92 and V.32bis, counted once at both ends, no
  retrain, the host's at the end that asked and the far end's at the
  other; `V90M_ESTATE` before data mode.
- `v90m_ec_status.peer_busy`: the far end cannot take our data now (LAPM's
  RNR, MNP's credit 0), so that a host or the supervisor does not read the
  T401 expiries meanwhile as a line in trouble. From voip-fixes (9e5b9f6).
  `test_v42` (flow control: 1 while the reader holds off, 0 after) and
  `test_ec_mnp` (the far end's credit 0 for 3 s: 1 for 2996 ms, then 0).
- ABI: `v90m_ec_status` grows by `peer_busy`, from 296 to 304 octets on
  x86-64 (208 to 212 with 32-bit longs and size_t, 224 to 232 on LLP64), so
  0.9.0's SONAME must change; `v90m_mem_size()` and `v90m_ec_mem_size()`
  are unchanged.

### Added, calling: the PCM downstream moves back in step at a reported slip (line E11)

The 0.8.0 follow-up's diagnosis, repaired: a host's `v90m_line_slip` now
reaches the V.90 and V.92 calling PCM downstream (`modem/v90arx`,
`v90arx_slip`), which moved by whole symbols at any slip and retrained
250 ms later (slips 15 s apart ended the call at the fourth). Without a
report nothing changes, sample for sample.
- Reported before its samples are given (or within 64 samples of it), an
  insertion is left out ahead of the interpolator, exactly (no bit wrong);
  a drop of up to 160 gets as many zeros in its place, a longer one only
  the 0 to 5 that put the data frame interval back (whole frames lost: a
  long hole ran the feedback away more often, measured). Reported later,
  what the receiver learnt goes back to a snapshot from before the slip
  (both snapshots, for a second late report), the symbol numbers move
  instead of the stream (by the nearest shift with the same interval), and
  the decisions since are made again from the outputs they were decided
  from (the last 1024 kept): a slip reported 20, 60, 100 ms late costs
  some 750, 2600, 4500 bits (V.90).
- The echo canceller's reference moves with the stream, and its own
  history with it (`ec_reline`): the echo reaches the modem through the
  host's buffer too (a one-sample insertion behind a hybrid at -16 dB
  retrained without it).
- The adaptation holds some 54 ms over each (the seam out of both lines,
  then the check); the check's last 192 decisions, those not held as
  fill, find a wrong shift (more than 1 in 8 far off), undone the same way
  (a false report costs some 2000 to 3000 bits). A shift of a multiple of
  6 cannot be checked and stands. A budget of 4 reports (one back every 5
  s and for each confirmed shift) bounds a host whose reports are wrong:
  one every 100 ms for a minute costs about 1 % of the bits and no
  restart. `V90M_OK` still means taken and counted, not acted on
  (docs/api.md).
- V.92's PCM upstream, on this receiver's clock, takes nothing of it: the
  network clock has not moved, the timing loop's correction stands while
  held (no bit wrong at the far end in the tests).
- `test_line_events`: section 3's V.90 and V.92 caller rows act on
  reports (all ten slips, +-1 to +-480: no restart, no stop, e.g. V.90 +40
  0 bits wrong against 12749 unreported; the false reports no restart);
  section 4 adds the caller to the report spam; new section 5: V.90 and
  V.92 on the clean bearer, mu-law, A-law and behind sim/dschan (2 km,
  hybrid echo, a 3 dB pad or a robbed bit): +1, -1, +40, -40, +160 15 s
  apart, 9 of them; every slip at its place up to +-480; reports 20, 60,
  100 ms late, insertions included; two late reports in a row; false
  reports; a slip next to a fill. On the clean bearer every one with no
  restart, but four of V.92's reported 60 or 100 ms late (docs/limits.md);
  behind sim/dschan insertions the same, drops still one retrain each
  (finish F3's runaway: with the check's undo disabled the same retrain).
- Memory: the calling engine's state grows by 6696 octets (the decision
  history and snapshots; x86-64, armv5 and armv7 alike); `v90m_mem_size`
  is the answering engine's and does not move (106568 on x86-64, 106256
  on armv5 and armv7).

### Added, either role: V.90's and V.92's V.34 upstream at 3429

The item 0.8.0's F19 left out. V.90 5.2 makes 3429 the digital modem's
optional upstream rate, 6.2 the analogue modem's. On by default;
`V90M_OPT_V34_NO_3429` keeps either end at 3000 / 3200 (the answerer's
INFO0d bit 25 and INFO1d's projection aside, below). Simulation, our own
pair, recorded callers, and one live caller (BinModem 6.2.5, below).
- Answering: INFO0d says the upstream may be at 3429 (V.90 Table 7 bit
  40, and with it bits 14 and 19, V.34 mode's 3429 supported and not
  disallowed), and INFO1d projects a rate for 3429 to a caller whose
  INFO0a has bits 14 and 19 (kept through a retrain's Phase 2). The
  upstream receiver (p34d) runs at 24000 / 7 exactly. With the opt-out
  INFO0d has none of bits 40, 14 and 19.
- INFO0d's bit 25 (up to 1664-point constellations) is set on every call,
  opt-out or not; it was 0. Without it a caller holds its V.34 upstream
  to 28800 (V.90 Table 9 NOTE 1): BinModem 6.2.5, live over SIP to our
  answerer, took 3429 and ran 28800 without the bit (its CP's upstream
  rates 0x7ff: 4800 to 28800) and 31200 with it (0x1fff: to 33600, as
  `v90m_get_phase2`'s `cp_up_rates` read them). Bits 14, 19 and 25
  are what every server of Gough Lui's recorded calls (2016) sends. In
  simulation a V.90 caller that chooses V.34 at 3429 runs 31200 both ways
  where it ran 28800, and at the other symbol rates the same rates with
  0.5 to 1.1 dB less SNR measured (`test_answer_v90_v34`; the caller's
  V.34 side taking bit 25: with it pinned to 0 the output is 0.8.x's to
  the line).
- INFO0d's bits 21:23 (the symbol rates' greatest difference in V.34
  mode) say 0, where they said 5: our V.34 engine runs one symbol rate
  both ways and refuses an INFO1a that asks two, which a caller could
  have done, and been retrained into again.
- Our receiver is a linear equaliser on an unprecoded signal, so a line
  whose top falls off does worse at 3429: INFO1d projects 3429 under 3000
  / 3200 unless the probing's 3750 Hz tone is within 3 dB of the band
  (`P2D_3429_TILT_DB10`, from simulated loop and codec responses: 9 to
  13 dB down cost 3429 one or two steps). As set, it keeps 3429 off every
  recorded real line (their 3750 Hz tone 4.9 to 41.7 dB down, per the
  0.9.0 review): dormant on real lines until it is calibrated live.
- INFO1d's projection per symbol rate is p2common's band model, as our
  calling side's INFO1c and V.34 answerer's choice already were: each
  tone's SNR held to the floor of the noise that follows the signal (36 dB
  under the whole), the 3750 Hz tone counted as 3429's top-edge witness;
  2 (4800, V.90's lowest V.34 upstream) at least, and above 12 only for a
  caller whose INFO0a has bit 25 (1664 points; kept through a retrain's
  Phase 2, `p2d_retrain_c1664`), though with that floor no rate projects
  14: 3200 tops at 12, 3429 at 13. Where 3429's gate (or the bench's
  force) would put a rate one step under 2, it projects 0, "cannot be
  used". Before, the
  tones' mean SNR, capped at 12, gave 3200 and 3429 the same 12 on any
  good line, and a USR 56K broke that tie for 3200 in every bench call.
  Now a flat line projects 3429 13, 3200 12, 3000 11 (12 each before);
  on the recorded USR and Conexant lines (their 3750 Hz tone 6 and 10.7
  dB down) 3429 has 12.9 and 12.2 to 3200's 12.5, 12 each before the
  gate, which takes 3429 to 11 there. 3000 is 11 on all of them, where
  it was 12: our INFO1d's bits change on every V.90 call (the recorded
  calls' replays and `test_v90_3429`'s opt-out hashes of what the caller
  heard), and a caller that broke the 3000 / 3200 tie for 3000 now has
  3200 projected higher.
  `-DP2D_3429_FORCE=1`, a bench's A/B build only, projects 3429 strictly
  over every other rate so that the caller must take it. A USR 56K
  (5.4.62) still took 3200 from that build, as a USR V.92 caller in
  Gough Lui's recordings did with the server projecting 3429 highest: the
  choice is the caller's (V.90 Table 10 bits 34:36).
- `v90m_get_phase2` (new, answering, versioned by size as
  `v90m_get_status`): a V.90 / V.92 Phase 2's INFO0 both ways (raw and
  decoded), INFO1d as we sent it, the caller's INFO1a, the probing's tilt
  at 3750 Hz, the build's 3429 knobs, and the MP / CP and data rates; its
  struct `v90m_phase2_t` (with `v90m_info0`, `v90m_p2_rate`).
  `V90M_ESTATE` until the Phase 2 is done, `V90M_ENOTSUP` calling.
  `make check` runs its test in the bench's build too (`BUILD/force`).
- A V.90 caller whose INFO1a takes 3429 for V.34 (Table 11, which our
  INFO0d's bits 14 and 19 now offer) is served at 3429, not retrained
  into the same choice.
- Calling: our INFO0a has bits 14 and 19; INFO1a takes 3429 when INFO0d
  has bit 40 and INFO1d projects it the most (the higher symbol rate on a
  tie).
- On our simulated flat lines the upstream goes from 28800 to 31200;
  33600 is carried when both MPs ask for it (TRN2d's rule stops at 31200
  through G.711). Rolled-off lines keep 3200 and their rate.
- Gough Lui's PCtel and Agere SV92 calls, whose INFO1a chose 3429, now
  pass Phase 3 at 3429 and decode the caller's CP (replay, open loop;
  before, Phase 3 was refused). `tools/replay-proof.sh gough` replays them
  (`tools/g711pair2rec.py` takes a WAV's channels).
- Not 3429: x2's and K56flex's upstream (3200 baud, as their clients are
  built); V.92's PCM upstream has no such rate.
- Struct sizes: `v90a_cfg` grows an int (`sr_mask`); `answer_t`'s spare
  octet is `peer0a` (the caller's INFO0a bits a retrain keeps). `v90m_mem_size()`: see the commit.
- `v90m_status` (0.8.1): answering V.90, rx reads the caller's upstream
  at 3000, 3200 or 3429; calling, tx. `test_getters_compat` reads 3429 at
  both ends of a V.90 call, and 3200 with `V90M_OPT_V34_NO_3429` at both.

### Added, either role: V.32bis rate renegotiation (8.1, 8.2)

V.32bis changes its rate without a retrain, as section 8 has it. Before,
only the calling modem answered a renegotiation and nothing began one: a
poor line always retrained, and a caller's renegotiation was garbage to
our answerer until it retrained. Simulation and our own pair only.
- Either role answers the far end's (8.2): its preamble (AA 56 T and CC
  8 T from a caller, AC and CA from an answerer) found by its reversal,
  R4, our preamble, R5 for 64 T (the rate our receiver's error allows),
  E, 24 T of ones, data. Answering, this is new.
- Either role begins one (8.1): R4 until the far R5 is read, E, ones,
  data; both ends at once is the same exchange with two R4s. None is begun
  when no rate of R4 is one the far end's own rate signal had (calling the
  answerer's R1, answering the caller's R2): that could only end in 8 Note
  2's cleardown. One of ours that ends in a retrain for any reason (no far
  preamble within 1 s and the round trip, no end within 3 s and the round
  trip, or the far end's retrain) makes the policy ask that far end for
  none again until it renegotiates itself (8 Note 3).
- Responding, the rate R5 asks for is the one our receiver's error allows
  but never below the lowest rate of R4 that we have, with all our rates
  below it (8.2), so a rate in common is never lost to our error.
- Data straight through, on flat lines: a receiver holds its data bits
  back from the first sign of a far preamble (its detector's run) and,
  once the preamble's reversal is heard, delivers those decided before the
  preamble began and drops the rest; a false sign gives them all back in
  order. In `test_caller` nothing is lost or added across 23
  renegotiations on six flat lines (5 ms to a satellite hop, 100 ppm), a
  few wrong bits at most at the boundary (2 bits in one of the 23). Not
  flat: a loop filter and 0.25 ms of band-edge group delay stay in step;
  0.5 ms (a call at 4800) left 9 of 30 directions some 12 bits out of step
  (docs/limits.md; not fixed in 0.9.0).
- The decisions sit behind one policy call every 10 ms of data mode
  (`v32_policy_fn` in `v32/v32.h`), for issue #23's supervisor to take
  over (`v32_set_policy`). The default: the error over the rate's limit for
  2 s renegotiates down to the rate it allows among those both ends have;
  with none lower, or with a far end that does not renegotiate, it
  retrains. A renegotiation down that ends in a retrain counts as that
  retrain, and the fourth with no good minute between ends the call, as
  before. 3 dB of room for a higher rate for 10 s renegotiates up, never
  within a hold-off of 1 min from the start of data mode and from any drop
  or retrain; a raise that the far R5 refuses, that ends in a retrain, or
  that a drop or retrain (either end's) follows within 30 s doubles it, up
  to 16 min.
- The host sees it as for V.34: `V90M_EV_DATA_STOPPED`, `V90M_EV_RATES`,
  `V90M_EV_DATA_MOVING`; `v90m_stats.renegotiations` now counts answering
  V.32bis too; `v90m_get_restarts` says whose (the far end's preamble, or
  ours: `rx_errors` for a drop, `ours` for a raise or a request). Calling,
  `orig_renegotiate` (the engine's, not public) asks for one.
- Behaviour: a line that turns bad costs one renegotiation (some 200 ms)
  where it cost a retrain (some 3 s); against a far end with no section 8
  the retrain comes 1 s later than before (`test_call`: 3.2 s after the
  line turned bad, was 2.15 s). On the packet bearer's +-100 ppm as
  slips, V.32bis now steps down to 9600 and holds 60 s both ways, 83.8 %
  of the data right (`test_bearer`; +100 ppm was lost after 31 s, -100 ppm
  64.5 % right), so `V.32bis/drift+100` is off the expected-lost list.
- Struct sizes: `v32_t` grows by the renegotiation's, the policy's and the
  receiver's hold (600 octets on x86-64, 584 on i386); `answer_t` and
  `orig_t`, whose unions have larger members, and so `v90m_mem_size()`,
  do not (both measured).

## 0.8.2 (2026-12-03)

A pre-release patch: 0.8.1 plus this one change, nothing else from the
0.9.0 work. **Not yet run live against an x2 client** (nor the emulated
Courier) with the new INFO0a: simulation and our own client only. The
ABI is 0.8.1's (no struct or API change), and the SONAME stays
`libv90modem.so.0.8`.

### Changed, answering: V.34 at 3429 with x2 offered

0.8.0's F19 left 3429 out of our INFO0a whenever x2 was offered, to keep
that INFO0a as the x2 clients had seen ours. On a server that offers x2
(the default on a mu-law line) every V.34-only caller, BinModem among
them, was then held to 3200 baud, 31200 bit/s at most. Now our INFO0a
says 3429 (V.34 Table 14 bits 14 and 19) with x2 offered too, and a
caller that goes on as V.34 gets 3429 by the probing, as without x2.
- Why that is safe: INFO0a goes before the caller can be told from an x2
  client (its CM offers V.34 and no PCM, as any V.34 caller's does), and
  an x2 client answers our L1 with its marker, never INFO1c, so only a
  V.34 caller reaches the choice of a symbol rate. The Courier's x2
  server test reads bits 23 and 24 of our INFO0a, and the I-modem's own
  INFO0a has bits 14 and 19 set (`docs/history/x2-facts.md` "Phase 2
  marker"). x2's upstream stays at 3200 baud (the marker's index 4).
- An x2 call is as before but for our INFO0a's samples: against our own
  x2 client the answerer's octets from the end of its INFO0 state on, the
  client's samples and the frames each end got are those of the code
  before the change (`test_orig_x2` `info0a_3429`). Simulation and our
  own client only: not yet run against a live x2 client or the emulated
  Courier.
- `V90M_OPT_V34_NO_3429` keeps the call as before, sample for sample
  (`test_v34_3429` case 13 against the hashes from before the change); a
  caller without 3429 gets the same call as before but for our INFO0a's
  samples.
- `test_v34_3429` cases 13 and 14: our V.34 caller and the test peer
  against an answerer with x2 offered train at 3429, 33600 both ways with
  the MPs past TRN's rule; through mu-law by the rule alone 31200 down /
  28800 up (was 28800 both ways at 3200), without a codec 31200 down /
  33600 up (was 28800 / 31200). `test_p2ans`: with x2 offered and the
  default mask INFO0a says 3429 and a clean line trains at 3429; the
  opt-out's mask keeps 3200.
- V.90's and V.92's V.34 upstream stay at 3000 / 3200 in 0.8.x (their
  3429 is 0.9.0's).

## 0.8.1 (2026-12-02)

A patch for hosts that want the symbol rate: 0.8.0 plus this one change,
nothing else from the 0.9.0 work. It is ABI-additive: `v90m_status` is
appended to (a program reads it through `v90m_get_status`'s size, so a
0.8.0 build keeps working), the SONAME stays `libv90modem.so.0.8`, and
the modem's signal is the same.

### Added

- The symbol rate of each direction in `v90m_status` (the ISP's request:
  a host can log whether a call used 3429 baud). Appended after `line`, so
  a 0.8 program keeps working (`v90m_get_status` fills the prefix its
  size asks for): `pad_080` (always 0; it takes the 4 octets of padding
  that ended 0.8.0's struct on a 64-bit host, so that what follows starts
  past every 0.8.0 library's `sizeof`), then `tx_sym_rate` and
  `rx_sym_rate`. These come first among the members appended after 0.8.0;
  0.9.0's `v90m_echo` (the link supervisor, stage 1) goes after them. A V.34 direction
  reads its symbol rate (2400, 3000, 3200, 3429; V.34 Table 1 also has
  2743 and 2800, which this modem does not use), a PCM direction 8000,
  any other modulation 0, and 0 before data mode; the data mode's in
  force or last reached, as `state.tx_bps` (docs/api.md "The symbol
  rates"). Answering V.90, x2 and K56flex: tx 8000, rx the caller's V.34
  upstream (V.90 3000 or 3200; x2 and K56flex 3200); calling, the other
  way round; V.92 with PCM upstream 8000 both ways.
  `v90m_status` grows from 352 to 360 octets on x86-64 (344 to 356 on
  i386); no other struct changes size, `v90m_mem_size()` is unchanged, and
  nothing the modem sends changes. `test_getters_compat`: a V.34 call
  between two of ours at 33600 reads 3429 both ways at both ends (the MPs
  pushed to 33600 as `test_v34_3429` does: through the API both ends send
  codec values, and the rate rule stops at 31200), 3200 at 28800 with
  `V90M_OPT_V34_NO_3429`, V.90's 3200 upstream with 8000 down, V.92's 8000
  both ways, x2's and K56flex's 3200 upstream; 0 before data mode, held
  after the end; 0.8.0's size gets its prefix alone. Simulation and own
  answerer only.

## 0.8.0 (2026-12-02)

Released on the owner's word ahead of the planned live runs (the V.90 Rd
check, D-Modem and BinModem including 3429 baud) and an ISP release
candidate: everything below is checked in simulation, replay of recorded
calls and CI (x86-64 gcc/clang/UBSan, ARMv7, big-endian, Windows build),
not yet on a live line unless it says so. 0.7.8's fixes are all in
(PR #11, PR #21, the K56flex slip gate).

### ABI (0.8.0)

SONAME `libv90modem.so.0.8`: rebuild every program against the new header
(a 0.7 program does not link to `.so.0.8`; the 0.7 source still builds,
see "Added, either role" below on the kept getters).

Grown public structs (a program that sizes one itself must change; the
library checks no struct's size but the memory of `v90m_init`):

| struct | 0.7.7 | 0.8.0 | why |
|---|---|---|---|
| `v90m_cfg` | 80 (x86-64), 56 (32-bit) | 88, 64 | `k56_shift` after `send_ci` (in a hole on 64-bit hosts: `user` and what follows `send_ci` move) and `options` at the end |
| `v90m_k56` | 20 | 36 | four fields appended |
| `v90m_diag` | 16 | 20 | `sd_phase48` appended |

Every other public struct keeps its size (`v90m_state` 36, `v90m_stats` 36,
`v90m_v34_cap` 12, `v90m_restarts` 32, `v90m_data_end` 48,
`v90m_negotiation` 28, `v90m_qc` 40, `v90m_ec_cfg` 136, `v90m_ec_status`
208 / 296 / 224 by the widths of its types), pinned by `test/api/test_api.c`.

New structs: `v90m_x2` (40), `v90m_hst_info` (32), `v90m_line_events`
(12), `v90m_status` (352 on x86-64, 344 on i386; versioned by its `size`,
so a later release appends to it without breaking a 0.8 program).

New functions: `v90m_get_x2`, `v90m_get_status` (the ten 0.7 getters stay,
as its thin parts), `v90m_get_mp_snr`, `v90m_ec_get_hst_info` (HST through
the XID), `v90m_line_gap`, `v90m_line_slip`, `v90m_line_hint` (the host's
line events), `v90m_v23_rts`, `v90m_v23_turn`. Nothing is removed. New
modulation `V90M_MOD_V23` (0x0800) and connection `V90M_CONN_V23`
(appended to the enum), the values of `v90m_v23_turn` (`V90M_V23_QUIET`,
`V90M_V23_RECEIVING`, `V90M_V23_SENDING`), `V90M_HST_VIA_*` and `V90M_HST_BY_*`
(for `v90m_hst_info`) and the limits `V90M_LINE_GAP_MAX`, `V90M_LINE_SLIP_MAX`.

New option bits (all off by default; `v90m_cfg.options`, or `modulations`
as in 0.7):

| bit | value | for |
|---|---|---|
| `V90M_OPT_HST_XID` | 0x80000 | answering HST through the V.42 XID |
| `V90M_OPT_X2_SERVER_RETRAIN` | 0x400000 | x2: a retrain of ours when our upstream is lost |
| `V90M_OPT_K56_REAL` | 0x800000 | K56flex: a real server's training |
| `V90M_OPT_K56_V1_NO_TRN1B` | 0x1000000 | K56flex version 1 without TRN1B |
| `V90M_OPT_X2_ALAW` | 0x2000000 | x2 on an A-law line (experimental) |
| `V90M_OPT_K56_ALAW` | 0x4000000 | K56flex on an A-law line (experimental) |
| `V90M_OPT_X2_UP31200` | 0x8000000 | x2: the client may send 31200 upstream |
| `V90M_OPT_K56_58_60` | 0x10000000 | K56flex 58000 and 60000 between two of our modems |
| `V90M_OPT_V23_HALF` | 0x20000000 | V.23 half duplex |
| `V90M_OPT_V23_CALLER_FWD` | 0x40000000 | V.23: the caller sends the forward channel |
| `V90M_OPT_V34_NO_3429` | 0x80000000 | V.34 without 3429 symbols a second |

(`V90M_OPT_NEG_EVENTS` 0x200000 and `V90M_OPT_NO_QC` 0x100000 are 0.7's.)

New causes: none. `V90M_CAUSE_RX_FRAMES` is 0.7.7's, at its released
value; x2 and K56flex only detect it as before (no retrain on `rx_frames`,
x2's own retrains notwithstanding), V.34 and V.90's upstream renegotiate
at the same rates (see below).

Memory (measured at 0.8.0 F15; 0.7.7 in brackets): `v90m_mem_size()` is
106568 on x86-64 (106320) and 106092 on i386 (105860);
`v90m_ec_mem_size()` is 54640 (50448) and 54396 (50196), V.44's history to
8192 octets being 4192 of it; `v90m_async_mem_size()` 1064, unchanged. On
32-bit ARM (ARMv5 and ARMv7, and CI's armv7hf) they are 106256 (106016) and
54396 (50200). The bounds in the header, `V90M_MEM_SIZE` (108 KiB, 110592) and
`V90M_EC_MEM_SIZE` (56 KiB, 57344), hold with room (4024 and 2704 octets on
x86-64): a host that sizes
its memory from them or from the functions is unaffected. The engines'
own growth behind these (x86-64, octets): `v90a_t` 55112 -> 62928, `x2d_t`
20360 -> 22720, `p34d_t` 25408 -> 25520, `v90arx_t` 19936 -> 19976,
`qamrx_t` 1112 -> 1136, `v34up_t` 9688 -> 9744, `k56d_t` 22848 -> 22976,
`hst_t` 11344 -> 11408; `x2c_t` (4176) and `k56c_t` (3888) are new (the
calling side's engines); in the endpoint
`v42lapm_t` 8976 -> 9024, `hst_link_t` 240 -> 264, `v44comp_enc_t`
19152 -> 23248, `v44comp_dec_t` 10336 -> 14432. Other additions are
ABI-additive over 0.7.7.

Added, either role: V.34 at 3429 symbols a second, 33600 bit/s (0.8.0
F19, owner's addition of 2026-12-01; on by default). BinModem's report:
our server never allowed 33.6k, as it offered V.34 at 2400, 3000 and 3200
only, 31200 at most. Now:
- Our INFO0 (INFO0a answering, INFO0c calling) says that 3429 is supported
  and that our transmitter may send it (V.34 Table 14 bits 14 and 19).
  Phase 2 takes 3429 when the far modem's INFO0 says the same and the
  probing favours it (the projected rates of the two directions together,
  as for the other symbol rates); its one carrier is 4/7 of it (1959 Hz,
  Table 2). Calling, INFO1c projects the answerer's rate at 3429 too, with
  its carrier and pre-emphasis filter. The MPs offer up to 33600 (with the
  far modem's 1664-point bit); renegotiation and retrains as at the other
  symbol rates.
- The modulator has the pulse (three symbols in seven samples) and the ten
  pre-emphasis filters at 3429; every timing at 3429 (the receiver's
  interpolation step, the carriers, S's detector, the pulse's delay) is
  worked out from 24000 / 7 exactly (`modem/v34sr.h`): the rounded 3429
  would be 125 ppm off.
- `V90M_OPT_V34_NO_3429` (0x80000000, either role, off by default): no
  3429, the call as 0.7.x made it, sample for sample. A far modem that
  does not allow 3429 gets the same call as before but for our INFO0's two
  bits (and its CRC).
- Not 3429: V.90's and V.92's V.34 upstream (V.90 5.2 makes 3000 and 3200
  the digital modem's mandatory pair, 3429 optional: our INFO0d and INFO1d
  are unchanged, and a V.90 caller whose INFO1a selects V.34 is served at
  2400, 3000 or 3200 as before); answering with x2 offered (x2's upstream
  is 3200, its marker's index 4, and its clients read our INFO0a's bits as
  they were seen: that INFO0a is unchanged); a K56flex client's upstream
  (3200 and nothing else, k56-facts.md "Phase 2": answering, a client whose
  INFO1c takes K56flex up gets 3200 and the flagged INFO1a as before;
  calling, our INFO0c after a K56flex agreement is unchanged).
- Through G.711 at the default level the rate rule (TRN's 9 dB and 3 dB a
  bit per symbol) gives 31200 at 3429 where it gave 28800 at 3200; 33600
  is taken on a clean line without a codec. `test_v34_3429`: both roles
  at every rate 4800 to 33600 through mu-law and A-law (31200 and 33600
  past the rule there, by the test, both ways without an error), the
  opt-out and a far end without 3429 against the hashes of calls made
  before F19, the caller's clock at +-100 ppm for 20 s, precoder and
  pre-emphasis, renegotiation, retrain, K56flex. Simulation and own
  answerer only; the live D-Modem and BinModem runs at 3429 are a release
  gate.

Bearer robustness (line E: the modems ride out what a packet bearer does
to them; docs/limits.md "A packet bearer's faults"):
- Answering V.90 and V.92: a renegotiation of ours whose Rd no S (V.92:
  Ru) answers by V.90 9.6.1's time retrains once (cause `rx_lost`) before
  the caller is taken for gone. Between the 0.7.7 merge and this change a
  caller still there, whose answer noise had hidden, was dropped about 6 s
  in (`V90M_STOP_SIGNAL`, `reneg_mp`; `test_v34align`'s 3 s of noise): it
  now comes back through the retrain. A caller that has gone still ends
  `V90M_END_LOST` with `v90m_data_end` `signal` in `reneg_mp` (never
  `V90M_END_RETRAIN_FAILED`), now when the retrain's Phase 2 fails: about
  17.2 s after it went (V.92 18.4 s), within 28 s, where it was 7.1 s
  (8.3 s). Silence at that time, or a second unanswered Rd in the call,
  ends it at once. `v90m_get_restarts` shows the one retrain, ours,
  `rx_lost`.
- Calling V.90 (and V.92): comfort noise in a packet bearer's hole is held
  as a hole of zeros was (line D's Bug B). A fill watch in the downstream
  receiver (v90arx) takes a window of 16 samples 18 dB under the data's
  level for fill: no adaptation of the equaliser, the estimate or the
  timing loop, no error counted by the line watch, until the fill has left
  the equaliser's span and the feedback line; the fill's symbols feed back
  nothing. Before, 10 ms of comfort noise at -50 dBm0 brought a retrain
  (some 7.3 s without data); a packet lost every 15 s ended the call at
  the retrain limit after about 50 s (`test_bearer` V.90 `loss`: now up,
  99.8 % delivered). A fill longer than 500 ms is a lost line, as before.
  Repeated or late packets (a shift of the PCM stream) still retrain.
- V.34 (both roles) and answering V.90's V.34 upstream renegotiate back up
  (audit §6; owner's decision D-E4: on by default). After a rate drop of
  ours, once our receiver's error has been good for a higher rate by
  Phase 4's own rule (TRN's: 9 dB and 3 dB a bit per symbol) for 5 s and
  our last renegotiation is at least the grace old (10 s, doubled after
  each up-step a drop followed within it, at most 60 s), we renegotiate
  with the higher ceiling, no higher than the rate the drop came from. A
  far end that does not take it is not asked again. The ceilings are
  still only lowered inside a renegotiation the far end began. A line
  36 dB, 26 dB for 5 s, 36 dB again: back at 26400 (V.34 answerer, from
  14400) 11.4 s after the line recovered, the V.34 caller at 26400 (from
  16800; 28800 before) in 16.8 s, V.90's upstream at 26400 (from 16800;
  28800) in 11.4 s; a line within 1 dB of an up-step's threshold for 300 s
  gives one up-step. Each up-step is a renegotiation of ours
  (`v90m_restarts`). The calling V.90 side's own up-steps
  are unchanged.
- V.34 (either role) and answering V.90's V.34 upstream: out of step with
  the far end's frames (0.7.7's watch, cause `rx_frames`), a renegotiation
  at the same rates, whose B1 puts the decoder back in step, where 0.7.7
  retrained (several seconds without data). Line D's bearer profiles
  (`test_bearer`, 60 s, bits checked both ways; 0.7.7's integration ->
  now): `dup` 1.73 M -> 2.19 M (retrains 6 -> 2), `late` 1.81 M -> 2.14 M
  (4 -> 2), `ht802v2` 2.99 M -> 3.03 M (2 -> 0), `audiocodes` 2.90 M ->
  3.17 M (2 -> 0). Every late packet and clock jerk of `test_v34align` is
  still caught and recovered. Not the controller's target (dup >= 96 % with
  no retrain): each shift still costs a renegotiation of both directions;
  that needs the decoder realigned in place (E10).
- x2 (answering): our receiver out of step with the client's frames in
  data mode (0.7.7's watch, cause `rx_frames`) starts our retrain (spec
  X1), whatever `V90M_OPT_X2_SERVER_RETRAIN` says (owner's decision D-E1);
  before, the upstream stayed garbled to the end of the call. A 20 ms late
  packet 5 s into data: data again 10.5 s later, the upstream clean. 30 s
  of clean data, or at the upstream's 27 dB: no retrain.
- K56flex (answering): out of step with the client's frames in data mode,
  the call ends `V90M_END_LOST` (`K56D_ERR_FRAMES`, appended to the
  diagnostics' names; owner's decision D-E2): we never retrain (decision
  14), and the upstream would stay garbled. A 20 ms late packet: the end
  2.5 s after it.
- K56flex (answering, 0.8.0 follow-up): a deaf upstream ends the call
  `V90M_END_LOST` (`K56D_ERR_DEAF`, appended to the diagnostics' names):
  the receiver's error over the rate's limit for 5 s in a row of data mode
  (x2's watch, whose answer there is a retrain; we never retrain nor
  renegotiate, decisions 13 and 14, so the end, as D-E2's). A one-sample
  slip of the bearer left that receiver out of lock (its error 2 to 20
  times the limit), unseen by the frame watch (no whole symbol moved) and
  far short of dead: 120 s of garbled upstream in `test_line_events`, now
  the end 5 s after the slip.
- `v90m_get_mp_snr` (new, ABI-additive): our receiver's SNR when we built
  our last MP, the figure our receive rate was chosen from (answering V.34
  and V.90, calling V.34; -1 otherwise). `v90m_stats.snr_db10` is what the
  receiver measures now, which after a retrain or a renegotiation, or on a
  line gone bad, can read far lower (a call read 5.7 dB where its MP was
  built on 36.6 dB); the header now says so.
- `v90m_stats.rtd`: a retrain's Phase 2 that has not measured the round
  trip no longer reads 0; the last measured stays (a call read 0 where
  Phase 2 had measured 3041 samples).
- A renegotiation of ours that gets no answer retrains at the spec's
  time: V.34 2500 ms + 2 round trips (11.6.2; was 6 s), answering V.90
  5000 ms + 2 round trips (9.6.1; was 6 s).
- Answering V.90 and V.92: the one retrain for an unanswered Rd a call
  gets is given back after a minute of data.
- `v90m_get_mp_snr` is the start-up's figure: a renegotiation does not
  change it; during a retrain's Phase 2 it is the last start-up's, then
  -1 until the new MP (the header said "the last MP").
- A bearer's slip no longer lowers the rate (the production review of
  0.7.8's port). The error watch reads the out-of-step decoder's errors
  about a second after a slip, before the frame watch can tell (two
  windows, 2.6 s), and dropped the rate; the restore that followed was
  timed from the last renegotiation, which every slip restarted, so slips
  6 to 8 s apart held a call at 4800 bit/s. Now the error watch's alarm is
  answered first by a renegotiation at the same ceilings (its B1 puts a
  slipped decoder back in step; cause `rx_errors`); the drop follows when
  the alarm comes again within 2.5 s of that renegotiation's data, or 3
  times running within 5 s of each, or when its B1 cannot be decoded. A
  retrain's start-up below the rate the call had before counts as a drop
  from it (a retrain measured during a slip had held the rate down for
  the rest of the call). The grace before a rate goes back
  up runs from the last time our ceiling moved (a drop, an up-step, a
  restore), not from the last renegotiation. A renegotiation for the
  frames raises the ceiling one step back towards a drop's rate (nothing
  measures it there); the far end's renegotiation after a drop of ours
  restores it whole, capped by what our receiver measures of its
  training. Cost on a line that really got worse: one renegotiation, and
  the drop some 2 s later. `test_slips` (late packets 6 to 15 s apart, 20
  and 40 ms, clean line, 120 s; bits checked at the answerer, 0.7.7 ->
  now): V.34 0.16-1.66 M -> 2.62-3.15 M, V.90's upstream 0.53-1.58 M ->
  2.63-3.16 M, never below the start's rate, no retrain (0.7.7 retrained
  on each and lost some of these calls). `make bearer-soak` (900 s, V.34):
  late 25.7 M -> 46.3 M, dup 25.8 M -> 45.5 M, AudioCodes 35.4 M ->
  48.8 M (0.7.8's port, as reviewed: 38.8, 39.8, 40.4); a sample slip
  every 1.25 s (drift-100) holds 503 s (0.7.7: 78 s).
- Nothing our receiver decodes from a renegotiation for the frames (or
  the error watch's first answer) to its B1 reaches `putbit`, and data
  mode comes back only on that B1 (it came back on the old one's count, so
  a caller that ignored our Rd looped through it).
- Our renegotiation for the frames that the caller never answers
  retrains with cause `rx_frames`, as 0.7.7 did, every time (before, a
  caller that ignored it met the caller-gone rule at its second slip).
  An up-step our own measure turns down, gaining nothing, doubles the
  grace (it was asked again every few seconds). A burst crossing both
  thresholds every 12 s for 300 s: the grace reaches 60 s, 6 drops and 6
  up-steps (`test_v34dx` burst_flap).

Added, the host's line events (the jitter gap/slip API; 0.6.0 queue item
10; shape agreed with nsdiald's owner, D-F5; ABI-additive but for
`v90m_status`, which appends `line`):
- `v90m_line_gap(m, first_sample, n)`: the host played fill in samples
  `first_sample .. + n - 1` of the modem's count (n up to
  `V90M_LINE_GAP_MAX`, 8000). The calling V.90 / V.92 receiver holds
  across it where the signal is 15 dB under the data's (its own fill
  watch: 18 dB); 20 ms of comfort noise with that watch forced off:
  a retrain unreported, held reported. A gap named on live data holds
  nothing. Other receivers: counted (they ride a fill out already).
- `v90m_line_slip(m, delta, at_sample)`: the host inserted (`delta > 0`)
  or dropped (`< 0`) a whole frame, up to `V90M_LINE_SLIP_MAX` (480)
  samples; `at_sample` makes the result the same whether the call comes
  before or after. `v90m_line_hint(m, approx_delta, at_sample)`: a step of
  about that much, up to 5 s back; 0 = alignment lost by an unknown
  amount. V.34's receiver (either role) and V.90's / V.92's V.34 upstream
  act on a slip report and on a hint of 0 (0.8.0 follow-up): once a run of
  bad symbols that follows the slip has lasted 400 ms, the error watch's
  same-rate renegotiation begins, not a second or so later (most slips
  about 12000 bits wrong, against some 29000 unreported); a run that ends
  sooner (a burst of noise) or none, and nothing. A false report costs
  nothing, and reports never bring more renegotiations than the line does
  (the error watch's rules, never after a relapse, two at once and one
  more every 5 s at most; a report never drops the rate nor holds up a
  drop). Other receivers, and hints with a size: counted only (in-place
  re-alignment needs line E9 to E11's slip hooks, not in 0.8.0).
- V.34 and V.90's V.34 upstream (0.8.0 follow-up): F19's resync in place
  of a drop for an unbroken run of bad symbols now starts its count
  afresh after a resync that held 2.5 s, for runs that begin at a hole in
  the signal (a bearer's fill: a late packet, a slip's) or follow a host's
  report, under a budget of four at once and one more every 4 s.
  test_slips' V.34 call with late packets every 5 s ends at 31200 (12000
  before). Runs with no hole (noise bursts, which leave the receiver as
  out of step as a slip does) keep F19's rule as it was: 1 s bursts every
  2.4 to 6 s give F19's drops and rates exactly (`test_v34_3429` case 11).
  A run counts as a slip's only when the hole opens it (within some 30
  symbols), not when one falls inside it; a slip's run past the budget
  drops, never F19's bypass instead (`test_v34_3429` case 12: bursts
  every 3 s each opened by a fill hole still drop). Limit, kept by design
  (owner's decision; the default ruling of the follow-up's review): a
  stream of bursts each opened by a hole, 4 to 5 s apart (up to 15 a
  minute), is indistinguishable from slips 4 to 5 s apart and is resynced
  at its rate as they are.
- Each: `V90M_OK`, `V90M_EINVAL` (out of range), `V90M_ESTATE` (no data
  moving: a no-op). `v90m_status.line` (`v90m_line_events`: `gaps_host`,
  `slips_host`, `hints`) counts those taken. `test/api/test_line_events.c`.
- Sizes on x86-64 (F15 re-pins): `v90m_mem_size()` 106480 -> 106504
  (the API's line state; 106568 with the follow-up's slip-report state
  in p34d, v34dx and v34up), `v90m_status` 336 -> 352; the V.90 / V.92
  calling receiver's state grows 8 octets (the fill watch's two levels),
  inside the union the answering state already sizes.

Changed, behaviour (the finish lane's audit §6 items):
- x2 (answering): a deaf upstream retrains, then ends (owner's decision
  D-F2; 0.6.0 had ruled no watchdog). The upstream receiver's error over
  the rate's limit for 5 s in a row of data mode starts our retrain (cause
  `rx_errors`); past the two a call, `V90M_END_RETRAIN_FAILED`. Noise RMS
  92 (some 23 dB), which held a call up with 46 % of the upstream bits
  wrong for 60 s: retrains at 5 s, again 5 s into the next data mode, ends.
  At x2's cleanest point (27 dB) and in every other x2 test: no retrain.
- V.92 (answering, PCM upstream): our rate drop in data mode comes sooner
  and holds (T21.10). Fewer than 13/16 of the decisions near their points
  in 8 of the last 16 windows of 64 ms asks for a drop of 4000 bit/s (not
  at the lowest rate), before the 9/16 watch would; and the drop's design
  takes the noise of the last half second of data mode when that is more
  than the start-up's. Noise up 10 dB in data (simulation): the drop 0.5 s
  after the rise and data again with PCM upstream, the upstream clean
  (before: 6.2 s late, then B1u failed and the call retrained to V.90; or,
  from RMS 40, 29 % of the bits wrong for 19.5 s). Up 5 dB: one drop of
  4000 bit/s (before: none, a bit in 3000 wrong). Steady lines, and every
  recorded call in the replay proof: no drop.

Audit 2 (`docs/history/audit-0.8.md`): six audits of 0.7.5, then their
fixes, a byte-identical refactor and bit-identical CPU work. Where a line
below says what 0.7.5 did, 0.7.6 and 0.7.7 did the same: 0.7.6's two fixes
touch none of it, nor does 0.7.7's frame watch beyond the V.34 receiver's
retrain on frames lost.

Added, calling: the x2 client (0.8.0 calling plan, spec X6). Calling with
`V90M_MOD_X2 | V90M_MOD_V34` is no longer `V90M_ENOTSUP`:
- Our CM is an x2 client's: ten marks of carrier before each CM and the
  V.21 carrier inverted after each (the I-modem's classifier needs the
  inversion; the ten marks after each step are ours, so that a V.8
  receiver which takes the step for a start bit spends it on them).
- A server whose INFO0a has bit 24 (CME; bit 23 alone, symmetric x2, is a
  digital caller's and not taken) gets our marker `4d` (high carrier,
  index 6, 3200 baud) 170 ms after its L1 began, in place of our L1, L2
  and INFO1c. On an A-law line only with `V90M_OPT_X2_ALAW` and the
  server's bit 21. Any other server: V.34 (or V.90) as before.
- Then the client to data mode (`modem/x2c`, `modem/x2demap`): our V.34
  upstream (S, S-bar, PP, TRN, J asking 16 points; S, S-bar, TRN, MP, MP',
  E on 16 points; B1 and data with 64 states, the non-linear encoder and
  expanded shaping), the server's script read from its preamble, the pad
  measured on its levels A, its record by its fields, the switch on the
  first all-ones frame after an acknowledged record (the server need not
  have heard our E), the start segment and data through a slicer that
  inverts x2map. `V90M_CONN_X2` as a caller, `v90m_get_x2` filled from our
  side (docs/api.md). A digital (4-wire) path only: no echo canceller,
  equaliser or timing recovery (docs/limits.md "x2 (calling)").
- Our rate change 2 s into data mode, to the highest index the decision
  noise and the ceilings allow (`max_up_bps`, the record's); upstream
  28800, or 31200 with `V90M_OPT_X2_UP31200` when the server's record and
  our measure of the line allow it.
- Retrains (spec X1, the client's side): ours by `v90m_retrain`, a
  downstream that loses more than 1 frame in 8 over 250 ms, or a rate
  change's start more than 1 in 8 wrong; the server's Tone B answered;
  two a call, the third ends it (`V90M_END_RETRAIN_FAILED`). A start-up
  that fails after the marker ends `V90M_END_X2_FAILED`, as answering.
- A-law with `V90M_OPT_X2_ALAW`, against our own answerer only.
- Diag: the family `X2C_ERR_*` (code 1800 and up, after the families of
  0.7). Simulation against our own answerer only.

Added, calling: the K56flex client, Phase 1 and 2 (0.8.0 calling plan C5).
Calling with `V90M_MOD_K56 | V90M_MOD_V34` is no longer `V90M_ENOTSUP`:
- V.8bis as the responding station (`v8bisr_t` in modem/v8bis; the
  answering side's initiating station is unchanged, instruction for
  instruction): the server's CRe or MRe heard (its pair in 20 ms of 10 ms
  windows, then its second segment), our CRd (1529 + 2225 Hz 400 ms, 1900
  Hz 100 ms), its CL, our MS with the K56flex block (the real client's
  layout; version 2, or 1 and 2 with `V90M_OPT_K56_V1`; the law octet
  A-law on an A-law line, where K56flex is offered only with
  `V90M_OPT_K56_ALAW`), its ACK(1). A CL offering none of our versions
  gets no MS.
- Then V.8 with a CM offering V.34 and no PCM (not an x2 client's, no CI),
  and V.34's Phase 2 with INFO1c's offset `0x001` (A-law `0x009`). An
  INFO1a flagged K56flex (offset bit 0) hands the call to the client
  (modem/k56c; its training: below). A NAK, no CRe before the answer
  tone, or an INFO1a without the flag: V.34 (or V.90) as before. With x2
  offered too, K56flex by V.8bis first, then x2.
- Diag: the family `K56C_ERR_*` (code 1900 and up).
- Then the client to data mode (C6; `modem/k56c`, `modem/k56dec`): the
  server's training received (R1, TRN1A with our robbed-bit measure,
  TRN1B or none, TRN1C with our pad and line measure, Js, silence 2, R2,
  TRN2A and MARK, TRN2B, its MP, MP' and E), every segment end taken from
  the signal; our upstream (S, S-bar, PP, TRN, J24 with the robbed
  symbols and pad until its R2, J', TRN, MP, MP', E, B1, data, GPC); the
  data start found from its E, at any shift; the data through an inverse
  of k56enc for the octets as they arrive (pad, robbed bits; A-law with
  MICA's sign). Both of our server's profiles, and a training without
  TRN1B. `V90M_CONN_K56FLEX` as a caller; `v90m_get_k56` filled from our
  side. A server's B1 that does not decode ends the call
  (`V90M_END_K56_FAILED`). Not here: our rate renegotiation and our
  retrain (docs/limits.md "K56flex (calling)"). Simulation against our
  own answerer only.

Added, either role: K56flex at 58000 and 60000 between our own ends
(0.8.0 calling plan C7, `V90M_OPT_K56_58_60` 0x10000000, experimental):
rate codes 14 and 15 with tables of our own construction (mu-law;
60000 not behind a 3 dB pad). Answering, a client's MP asking 14 or 15 is
served it with the option, 56000 without (as before); calling, our MP
asks up to 15 where the line allows. `v34_mp_build_k56` carries rate code
15 in an MP. Simulation, our own pair only.

Changed, V.42 (either role, our XID command as the originator; 0.8.0
calling plan C4, spec X6): an XID command that goes unanswered is sent
again with its optional functions in the other form, by turns: 3 octets
first (as since 0.7, byte for byte), then 4, then 3 ... (V.42 Table 11a;
an I-modem answers only the 3-octet form, a peer may want 4). An XID
answered at once is unchanged; responses keep the command's form; the
answering endpoint sends no command. `v90m_ec_mem_size()` unchanged (the
flag sits in padding).

Added, answering: HST started through the V.42 XID, as a U.S. Robotics
Courier calling a Courier starts it (`V90M_OPT_HST_XID`, off by default;
docs/answering.md):
- `V90M_OPT_HST_XID` (0x80000), meaningful with `V90M_MOD_HST` and an
  endpoint linked (`v90m_ec_link_hst`); calling: ignored. On a V.22bis
  call at 2400 bit/s our LAPM answers a caller's XID that carries the USR
  "HST" parameter set (V.42 Table 11c, PI 0xFF "HST"; 0xC0 with bit 0 and
  9600 among its rates) with our own set (flags theirs & 0x0F, rates
  theirs & ours, 0xF1 echoed) and, in that response, no compression set.
  The caller's DM within 3 s (or its carrier lost for 60 ms, the DM lost)
  switches the call: our V.22bis carrier off at the end of the octet in
  hand, 935 ms of silence (after a lost DM counted from where the DM would have ended), the Courier's short training at 9600 (AB 72,
  CD 8, A C C B, TRN 189, the scrambler carried on from AB and CD), the
  agreed back channel (450, or 300 with flags bit 3), MNP-HST with no LR
  (the caller's first frame confirms it), then the 0.7 HST engine (rate
  changes, reversals, watchdogs) with no post-LA retrain; every short training of ours on such a call (a retrain, recovery, a 0x2R, a reversal's) is the Courier's short form again. Events:
  `DATA_STOPPED` at the switch (`connected` stays 1, modulation still
  V.22bis), then `RATES` (HST, 9600 / 450) and `DATA_MOVING`; no second
  `CONNECTED`. No back channel 3 s after our first AB:
  `V90M_END_HST_FAILED`.
- `v90m_ec_get_hst_info` (`v90m_hst_info`, `V90M_HST_VIA_*`,
  `V90M_HST_BY_*`): how the call's HST was agreed, via the LR (0.7's path)
  or the XID, both ends' 0xC0 flags and rates and 0xF1, and what
  committed an XID call (the DM, or the carrier lost).
- Behaviour changes only with the option: off, nothing changes; on,
  nothing changes for a caller whose XID has no such set, or that answers
  our set with SABME (it gets LAPM, with no compression), for a V.22 call
  at 1200, or with `max_down_bps` under 9600. V.32bis and V.34 calls never
  offer the set. 16800 is still not offered (rates 0x7C), and the 0.7
  path's training is unchanged.
- `v90m-replay -X` (with `-H`), and with `-F` an `hst-xid` report; the
  replay proof's `hstx` set (848 runs).
- Simulation and the public recording only (a Courier V.Everything
  calling a Courier I-Modem, replayed open-loop: docs/testing.md); not yet
  against the owner's Courier.

Added, either role; nothing changes for a program that does not use it (the
transmitted and received signal are as 0.7.7's):
- V.23 (`V90M_MOD_V23`, 0x0800, either role, not in the defaults;
  `V90M_CONN_V23` 13): a 1200 bit/s forward channel (600 in mode 1) and a
  75 bit/s backward channel, start-stop, no error control. By default the
  answering end sends forward (videotex); `V90M_OPT_V23_CALLER_FWD`
  (0x40000000) turns it round, `V90M_OPT_V23_HALF` (0x20000000) makes it half
  duplex, turned round with `v90m_v23_rts` and watched with
  `v90m_v23_turn` (`V90M_V23_QUIET`, `_SENDING`, `_RECEIVING`); mode 1 by
  the forward channel's rate ceiling under 1200. Chosen by V.8, or without
  it: answering, after the answer tone when V.22 and V.21 are not offered,
  else where their waits end (V.23 never shortens them); calling, on the
  answerer's mark after ANS. From Matthew Harrold's `add_v23` branch: the
  V.8 path, the receive band-passes, `test/test_v23.c` and test_orig's V.23
  case (his start and data path were replaced). The start, the half-duplex
  turnaround and the calling side's ear after ANS follow BinModem (ArcLamp,
  taken with permission: `crates/datapump/src/bell202.rs`, and `v23.rs` and
  `crates/modem/src/automode.rs` from its GitHub main). Simulation and own
  answerer only ([limits.md](docs/limits.md), "V.23"). `v90m_mem_size()`
  unchanged (the engine lives in the unions).
- `v90m_get_negotiation` (`v90m_negotiation`, `v90m_basis`, `V90M_V8_*`):
  whether the far modem's V.8 menu was received, the modes and PCM bits of
  CM and JM, and the modulation the start-up is on with its reason: chosen
  by V.8, by V.92 Quick Connect, heard, or a fallback tried on a caller
  without V.8 with nothing heard yet.
- `v90m_basis_name`, the short name of a `v90m_basis` for a log line, as
  the other public enums' name helpers.
- `V90M_EV_NEGOTIATION`, appended to `v90m_event` and sent only with the new
  option `V90M_OPT_NEG_EVENTS`: it, or the start-up diagnostics' phase or
  modulation, changed before data mode.
- Source compatibility: a `switch` over `v90m_event` without `default` needs
  a case for it (`-Wswitch`); binaries are unaffected.
- Simulation and own answerer only.

Changed, answering V.92 Quick Connect (ANS-B2, audit R8): TONEq is heard
under the hybrid's echo of our own ANSpcm. The watch listens through a
2100 Hz notch, and the 10 ms block in which the echo's sign turns
(every 451.5 ms) neither counts toward TONEq nor breaks its run. In the
simulator a TONEq 14 dB under the echo is taken within 114 ms; with the
hybrid's echo at 0.7 and 1.0 of our level, where the call used to fall
back to V.8 about 2 s later, Quick Connect now goes on. Nothing but 980
Hz counts: no false TONEq on the echo alone or a V.8 CM under it. The
replay proof's runs are identical.

Changed, answering V.90 / V.92 Phase 2 (V.90 9.2.1.2.5 and 9.2.1.2.6):
where Phase 2 used to fail, it now retrains within itself (70 ms of
silence, Tone B, and on from the Tone A reversal; counted with the
9.2.1.2.3 recoveries, at most 4): when no Tone A follows our L2, and when
no INFO1a comes and the caller then sends Tone A or INFOMARKSa. With
neither within 2 s and a round trip of INFO1a's time-out, Phase 2 ends
with `P2D_ERR_INFO1A`, that much later than before. A caller that does not
answer our retrain (no Tone A reversal within 2 s, two round trips and
300 ms, its own 9.2.2.2.4 window) ends Phase 2 with the error that began
the retrain (`P2D_ERR_TONE_A` or `P2D_ERR_INFO1A`), about 2.5 s later than
before; INFOMARKSa is a frame hunter's last 60 bits all ones.

Changed, V.42 endpoint (MNP-C4, owner D-F4): V.44's history goes up to
8192 octets. A caller's XID that offers more than 4096 is taken up to 8192
in either direction; our own offer stays 4096 unless `lapm.v44_p3_*` asks
for more (now 512..8192), and a value set below 4096 still bounds what is
taken. `v90m_ec_mem_size()` grows from 50536 to 54640 octets on x86-64
and `V90M_EC_MEM_SIZE` from 50 to 56 KiB (see ABI above): a host that
sizes its endpoints from either is unaffected.

Added, either role (API-I1, owner D-F3): `v90m_get_status(m, s, size)`
fills one versioned `v90m_status` with what the ten getters give
(`state`, `stats`, `diag`, `v34_cap`, `restarts`, `k56`, `x2`, `qc`,
`data_end`, `negotiation`), field for field the same. It fills
`min(size, sizeof)` octets, so a program built against this struct keeps
working when a later release appends to it; it returns the library's own
size. The 0.7 getters stay, unchanged, and are deprecated for new code;
none is dropped (source compatible: nsdiald and v90d rebuild as they are).

Added, either role: `v90m_cfg.options`, a `uint32_t` field of its own for
the `V90M_OPT_*` bits (bits 16 and up of `modulations` are nearly all
taken in 0.8.0). In 0.8 the options are still taken from `modulations`
as well, and the two are joined; a bit in `options` that is no option is
`V90M_EINVAL`. `v90m_cfg` grows by it (x86-64 80 -> 88 octets, 32-bit
60 -> 64), appended: the other fields keep their offsets.

Added, answering V.92 Quick Connect (V.92 9.2.4.2): when K56flex is offered
and our V.8bis sends CRe, a caller's QC2a in answer to it is now taken: CRe
stops, QCA2d goes out on V.21(L), and the short Phase 1 follows as after a
QC1a; with no TONEq, ANSam and V.8 follow and a QC1a there is still taken
(9.2.4.3, 9.2.4.1). `v90m_get_qc` reports it as a QC1a of the same UQTS and P. With Quick
Connect off the QC2a is heard and V.8 follows. Checked against the
simulated caller only (no recorded call holds a V.8bis frame).

Changed, answering K56flex (0.8.0 review):
- The upstream rate our MP asks of the client is now at most what the
  line gave its training, by V.34's and V.90's own rule (9 dB and 3 dB a
  bit per symbol, measured on its TRN and MP under the echo of our
  TRN2B). Before, the highest rate of its mask, whatever the line: on the
  simulated line (35-38 dB) 31200 where the rule gives 26400 or 28800, and
  a trellis error event's worth of upstream bits (46 to 113) was lost now
  and then, at some alignments of our data against its upstream (K1 moved
  ours onto one). Simulation and own answerer only.
- Its E is taken only with its signal there: the decisions on a silent
  line made 20 ones now and then (a client gone silent before its E was
  taken to have sent one, then B1 failed).
- Its J' is taken on the J24's own grid too (24, 48 or 72 bits after the
  last good J), as before 0.8.0's K4 change narrowed it: one J word hit by
  noise just before J' no longer ends the training.

Changed, answering K56flex (spec K1, the clean-room x2/K56flex gap spec):
- Our MP' is held until 120 ms after the client's E is heard, then E and
  B1 (V.34 11.4.1.1.5; a Lucent server does so, and a real client given
  B1 before its E gave up). MP' grows from 704 symbols in steps of 264,
  so the data still starts on the grid of 24. Before, MP' was 704 and B1
  went out on a fixed schedule, before the client's E on any path with a
  round trip. No E: the call ends as before (`K56D_ERR_NO_E`, 2 s after
  our MP' began). Simulation and own answerer only.
- Silence 2 now ends where R2 falls on the grid of 24 counted from TRN1B
  (spec K2): at least 12288 symbols, then up to 16 more. A client that
  counts its frame grid from R2 (an MT5634MU against a real server) and
  one that counts from TRN1B (SM56) now see the same data start; before,
  R2 sat 8 or 16 symbols off it on two calls in three. Simulation, SM56
  and own answerer only.

- What real clients send upstream (spec K4): their J' is taken at any
  symbol boundary up to 22 bits past the J24's (an MT5634MU's came one
  symbol off; an odd bit offset is still refused), and an MD announced in
  INFO1c is waited out (the upstream S, S-bar, MD, S, S-bar, PP, TRN of
  V.34 11.3.1.2; before, the first S was taken and the call failed
  `K56D_ERR_NO_J`). Checked unchanged: S ending out of phase, 96-bit MPs
  with one MP', a 9600-symbol TRN after J', B1 without a scrambler reset,
  an HSF-style MP (9600 up, 52000 down). Simulation and own answerer
  only.

Changed, answering K56flex's V.8bis (spec K8):
- The client's CRd is taken from 20 ms of its 1529 + 2225 Hz pair (10 ms
  windows every 5 ms, three in a row), or from 60 ms of its 1900 Hz alone,
  instead of 150 ms of the pair. A Cisco gateway was seen muting V.8bis's
  dual tones after 23 to 40 ms; such a CRd was never taken before. A
  muted pair between the two is waited out. Our CL still follows the CRd's
  end by 120 ms; that end is now seen up to 5 ms sooner (a CL 5 ms
  earlier). Simulation, and Gough Lui's recordings: every CRd the 0.7
  detector found is found, 135 ms sooner.

Changed, answering V.90 (spec 4.3, from D-Modem's emulated Agere client):
- The sign-selection metric of the downstream encoder clamps the spectral
  shaping coefficients b1 and b2 to magnitude 1 (V.90 5.4.5.6's limit). An
  Agere client's CP has asked for b2 = -65/64 in a data-mode retrain; with
  a Nyquist null asked (a1 near -1) such a b put a coherent 4000 Hz line in
  the downstream (12 % of the power; 8.5 to 12.4 % in our encoder's test),
  now none. The client decodes through the trellis, not the metric, so
  nothing it knows changes; with every coefficient within +-1 the signs
  are as before. Simulation only.

Changed, answering V.34-family Phase 2 (V.34, V.90, V.92, x2, K56flex):
- A Tone B phase reversal is taken only when the line is quiet after it
  (spec K5; V.34 11.2.1.1.3: the caller holds Tone B 10 ms, then is
  silent): its 1200 Hz power from 12 ms after it to our own reversal must
  be under 1/8 of Tone B's before it. The start of an INFO0c sent again
  (an MT5634MU does so 100 ms into its Tone B) read as a reversal; we then
  started probing against a caller still in INFO0. Our reversal goes out
  at the same sample as before for every real one. After a repeated
  INFO0c, Tone B must be heard afresh (20 ms from the frame's end) before
  our reversal (V.34 11.2.2.2.1). Simulation and own answerer only.

Added, answering K56flex:
- `V90M_OPT_K56_REAL` (EXPERIMENTAL, spec K3): K56flex's training with a
  real server's lengths, measured from Gough Lui's server: TRN1C 16416,
  Js repeated until the client's S is heard and 0.3 s more (no S within
  11 s: `V90M_END_K56_FAILED`), TRN2A 8320, TRN2B at least 4080. Off by
  default; SM56 connects with it as without (RBS 0, 08, 24).
- `v90m_k56` grows four fields (`sizeof` 20 -> 36): `profile` (0 SM56's,
  1 the real one), `law` (0 mu, 1 A), `trn1b` (TRN1B sent), `js_words`
  (J words in our Js), all 0 until K56flex's start-up ran in the call. For
  the host's log of a live A/B.
- `v90m-replay -R`: with `-k`, `V90M_OPT_K56_REAL`.
- `V90M_OPT_K56_ALAW` (EXPERIMENTAL, spec K7): K56flex offered on an
  A-law line through V.8bis (the CL's law octet 0xc0), Phase 2 (INFO1c
  0x009 taken, INFO1a 0x005), the training on A-law codes (those of the
  real A-law server in Gough Lui's recording) and data at 0 dB on the
  A-law tables: MICA-firmware-derived data from cryan209/v90modem, used
  by owner ruling (2026-12-01), which are our mu-law tables' indices read
  as A-law codes, with a data sign bit of 1 sent negative (MICA's sense;
  mu-law keeps SM56's, which SM56 alone accepts) and the shaping signs on
  the A-law running sum. Validated on Gough's A-law call at 48000 / 0 dB
  (B1 265 of 265 ones, 16 V.42 frames with good FCS). A client asking 3
  or 6 dB (no A-law training levels) ends the call at its J24
  (`V90M_END_K56_FAILED`; the engine's new error `K56D_ERR_LAW`).
  `v90m_k56.law` 1. `v90m-replay -L`. Simulation, and replay of Gough's
  call (the client's S and J24, then the recording's open-loop limits).
- `v90m_diag.sd_phase48` (`sizeof(v90m_diag)` 16 -> 20): answering V.90,
  our first Sd against the start of the caller's Ja at our port, modulo
  48 samples (spec 4.3: an Agere's TRN1d verdict depends on it), -1
  before; for the host's log of the next FRITZ!Box / Agere call. Ja's
  start as timed from the first Ja frame our receiver decodes (Ja's own,
  or a whole DIL descriptor after it).
- `V90M_OPT_K56_V1_NO_TRN1B` (EXPERIMENTAL, spec K6; with
  `V90M_OPT_K56_V1`): a client whose MS selected version 1 gets the
  training without TRN1B (R1, TRN1A, TRN1C, Js), the grid of 24 counted
  from TRN1C (our choice). For the live WebTV test only; alone it changes
  nothing.
- `v90m_cfg.k56_shift` (EXPERIMENTAL): our first data symbol this many
  symbols (0..23) past that grid, for a live A/B with a client found off
  it; default 0. Outside 0..23: `V90M_EINVAL`. The field fills a hole of
  the struct on 64-bit hosts (`sizeof(v90m_cfg)` 80 there); on 32-bit
  ARM it grows 56 -> 60.

Fixed, answering K56flex:
- Phase 4 locks again after a slip of the client's stream. An adaptive
  jitter buffer on a packet bearer re-times its playout and moves the
  stream by a few samples to some 20 ms (2 to 20 ms). During the client's
  MP and up to its E, the 2 s our Phase 4 receiver decides on 16 points,
  that turned the carrier by the slip's length, the carrier loop's
  frequency was driven away for good, the client's MP' and E were never
  decoded, and the call ended `K56D_ERR_NO_E`. When a decision is far from
  every point and the receiver's MSE is -18 dB or worse, the carrier and
  timing loops now take the quadrant's centre in place of the 16-point
  decision (`V34UP_GATE_LOCK`; x2's Phase 4 receiver too, line E, which
  had the same weakness). On a clean line nothing changes; on a noisy
  line, whose MSE passes -18 dB, decisions move a little (x2 at 23 dB,
  already about half wrong: 687372 to 736796 bad bits of 1.48 M; at 27
  dB 89 to 98 bad bits). A slip in the client's MP' or E (x2) still ends
  the call (docs/limits.md).
- A K56flex retrain whose INFO1c flags K56flex again keeps 3200 baud
  (`P2N_K56_KEEP`, set by the retrain only). A slip during its L1 / L2
  made the probing measure the line at 10 dB, 2400 baud was chosen, INFO1a
  went out without the flag, and the call ended (no way back to V.34 from
  there). Now one bad probe no longer drops K56flex.
- Seen live with BinModem 6.1.2 on 2026-12-01 over a rough bearer: its
  retrain, then K56flex lost. Found and checked in simulation:
  `k56_slip_tests` in `test_answer_k56` (6 cases: 40 samples dropped or 15
  played again 1.5 s after the client's MP, in a first start-up and in a
  retrain's; 80 played again or 40 dropped 300 ms into a retrain's
  L1 / L2), each ending in K56flex at 3200 baud and 56000 down, no bad bit.
  Simulation and own answerer only.

Changed (V.34, both roles; Will Sowerbutts, from his voip-fixes):
- When the round trip is past 160 ms (a packet network), the far echo is
  searched for in Phase 3, the start-up's and every retrain's, rather than
  taken to be at the round trip Phase 2 measured: a jitter buffer may have
  moved it since. TRN is longer for the search, by 0.2 to 0.5 s (1.7 s at
  most). A calling modem without a far echo no longer loses downstream at a
  long round trip (docs/limits.md: 28800 at 300 ms and 12000 at 400 ms
  before; now 31200 at both). `v90m_mem_size()` grows by 32 octets. The
  answering modem's echo cancellers can be read by the library's own tests
  (`answer_v34_echo`, internal; not in the public API).

Fixed, Phase 2 (from 0.7.8; PR #21, Matthew Harrold):
- Phase 2 (V.34 and V.90, either end) no longer fails when
  `v90m_cfg.echo_delay` is over 202 samples (25 ms). Each end owes a
  reversal 40 ms after the far end's reached the line; with our own path
  that long, ours is already due when theirs is heard, and the code meant
  to send it at once never did. The call ended in Phase 2 (calling V.34:
  `P2L_ERR_REV`, the answerer `P2N_ERR_REV`; calling V.90:
  `P2L_ERR_INFO1A`). Now the reversal goes out at once: late at the line
  by the delay less 202 samples, which no host can avoid, and the far
  end's round-trip measure is long by as much. -1 (measure it, the
  default) and any delay up to 202 behave as before. The HT813's FXO
  driver puts our echo 295 samples back; the calling modem's echo
  canceller needs `echo_delay` near 270 to reach it, and with that every
  call had failed in Phase 2. With the fix, V.34 and V.90 calls connect
  (tried against v90d's answerer on an HT801, over an analogue line).

Changed, answering V.90 and V.34 (the upstream rate; v90d's field report,
WebTV behind an HT802: 26400 up, 1.6 to 3.8 % of the V.42 frames lost, no
retrain):
- V.90: the start-up's upstream rate is taken from the SNR data mode is
  expected to give, not TRN2d's alone. The caller's encoder (an ATA's, a
  line card's) quantises the echo of our downstream with the caller's
  signal, and our downstream is louder in data mode (the caller's CP) than
  in TRN2d (its CPt): its noise grows by up to 3 dB there. The growth is
  reckoned from the echo canceller's taps, our TRN2d's power and the most
  power INFO0d allows the caller to ask of us; none with `rx_linear`.
  Behind an echo as loud as the caller (`test_v90_ata`, ATA echo 6 and 10
  dB) the upstream starts a step or two lower (19200 -> 14400, 21600 ->
  19200), where data mode's SNR grants it; lines with a weaker echo are
  unchanged. Simulation and own caller only.
- V.90 and V.34: the error watch that lowers the upstream rate counts up on
  a symbol over the rate's limit and down on one under it; any one symbol
  under the limit used to start its second again, and a line a dB short of
  the rate (28.5 dB against 26400's 29.2) was never given up. The rate a
  drop goes to is read from the error's mean over about 0.6 s (kept from
  the data mode before a renegotiation whose B1 failed), not one 64-symbol
  reading (+-1.5 dB): on `test_p34`'s line that drops to 28 dB, 19200 in 16
  of 16 noise sequences (was 16800 in 3 of them).

Changed, the upstream QAM receiver (answering V.34, V.90, x2, K56flex; the
0.6.0 audit's queue item 2):
- The click threshold in data mode follows the line's data-mode level (an
  average over about a second of the samples it lets through), starting
  from the level at S as before, and stops at 28672: a full-scale click
  is now blanked on a line at -9.7 dBm0 at S too (before, on none louder than
  about -12 dBm0 at S: 114 bits lost to one click 9 s into data mode in
  `test_answer_v34`'s `click_hot_line`, now 80), and a line that grows 8 dB louder in data
  mode no longer has its real peaks blanked. Lines whose data-mode level is above about -7.8
  dBm0 (about -9.2 dBm0 at S on a typical line), whose own peaks reach full
  scale, are not blanked at all, as before.
  `v90m_mem_size()` grows by 8 octets a receiver.

Fixed:
- Answering V.90: a rate renegotiation we begin (when the upstream gets
  worse) waits for the caller's answer. 0.7.5
  took the CP, CP' and E of the start-up's Phase 4 for this one's, sent one
  MP and B1d and went back to data mode 0.13 s after its Rd without hearing
  the caller (V.90 9.6.1.1.1: MP until CP). Behind a 300 ms round trip it
  then took the caller's S, its answer to our Rd, for a second
  renegotiation; with the caller gone and noise or a reorder tone on the
  line it renegotiated every 1.1 s and never ended the call.
- Answering V.90: a caller that hangs up in data mode and leaves noise or a
  tone on the line (a reorder tone) ends the call, `V90M_END_LOST`, about
  7.1 s after it went. The receiver's error starts our renegotiation, and
  when no S has answered its Rd by V.90 9.6.1's limit the caller is taken
  as gone (`P34_ERR_CARRIER`, `v90m_data_end`: `signal` in `reneg_mp`) in
  place of 9.6.1's retrain, which nothing would answer (docs/answering.md,
  "When the caller hangs up"). A caller that answers with S and then stalls
  is still retrained. (Line E, above, puts one retrain before that end:
  about 17.2 s now.)
- Answering V.92: the same, about 8.3 s after the caller went (8.7 s with
  a reorder tone); the call stayed up before, its carrier watch hearing a
  signal and the decoder flagging nothing. A new watch on the upstream
  decisions (fewer than 9/16 within a quarter of the spacing of their
  point, in 5 of 16 windows of 64 ms; noise or a tone sits there half the
  time, a caller 98 % on the simulator) asks for a rate drop; a drop of
  ours whose Rd no Ru answers by its time limit ends the call as lost
  (`V92D_ERR_CARRIER`). The same watch makes the rate drop come on a
  noisy line where the decoder's flagged frames did not (the 0.6 audit's
  T21.10, in part; docs/limits.md).
- V.90's 9.4.1 limit is now checked from INFO1a in every pre-data state,
  not only from Ri on (the silence a caller's CPs ask for in Phase 4
  included); a Phase 3 whose own limits have not fired cannot
  carry the start-up past 15 s plus five round trips without a retrain.
- Diagnostics: a V.90 start-up stopped in P34_SIL or P34_RT outside a
  renegotiation is reported as a retrain's Phase 4, not data mode. The
  tone detector's block counter saturates instead of overflowing after
  about 248 days of a continuous tone.
- Answering V.90 and V.92 (and V.34 after a V.90 Phase 2): `v90m_retrain`
  is refused with `V90M_ESTATE` when its retrain would be past the retrain
  limit (three begun without a minute of data mode between them), and the
  call is kept, as on the calling side. 0.7.5 returned `V90M_OK` and ended
  the call at once with `V90M_END_RETRAIN_FAILED`. Answering V.34 refuses
  the retrain that would be its fifth in a row without data mode between
  (it cannot be reached from data mode). The docs now give each
  modulation's limit as the code has it (V.34's is the fifth in a row, not
  the fourth).
- Answering V.90, V.92 and V.34: a start-up that never reached data mode
  ends `V90M_END_FAILED` ("no connection was made") also when the retrain
  limit ended it. Since 0.7.5 V.90's Phase 4 retrains (on its 9.4.1 limit,
  and on Tone A), and the fourth such retrain before any data mode ended the
  call `V90M_END_RETRAIN_FAILED`.
- Answering, a V.92 Quick Connect that falls back to V.8 (no TONEq) and
  then gets no CM: `v90m_state.used_v8` reads 0 (0.7.5 kept the 1 the QC1a
  set), `v90m_get_negotiation` says `V90M_BASIS_TRYING` for the fallbacks,
  and the Bell 212A tone and V.21 are tried after V.22bis as for any caller
  without V.8 (0.7.5 skipped them). With HST offered, such a caller no
  longer meets the HST wait: the QC1a decided against HST, and the endpoint
  linked before the call may be gone by then.
- The S detector that re-acquires a later S (V.90's Phase 3, a
  renegotiation of V.34, V.90, x2 or K56flex out of data mode) holds the
  points it reads to +-(2^30 - 1): at full scale, which only hostile input
  reaches, its energies and pair sums overflowed (undefined behaviour).
  Real lines stay far below it; nothing they do changes.
- Answering x2: the client's retrain request (its Tone A), which ends the
  call with `V90M_END_RETRAIN_FAILED`, is counted in `v90m_stats.retrains`
  and as the far end's in `v90m_get_restarts`, as K56flex's is (0.7.5 left
  it out of both).
- Calling V.90: `v90m_cleardown` with the downstream already gone ends as
  `V90M_END_CLEARDOWN_OURS` (0.7.5's carrier and renegotiation limits fired
  first and ended it as lost), and our cleardown is no longer counted as a
  renegotiation of the far end's in `v90m_get_restarts`. Calling V.34: a
  Phase 2 retrain the answerer began with Tone A is counted as the far
  end's, and Phase 2 retrains are no longer lost from the counts when that
  Phase 2 fails. `answer_v90_cfg` clamps `max_tx_code` as `answer_init`
  does.
- HST, holding the back channel: a caller that hangs up ends the call
  `V90M_END_LOST` about 10 s on, as documented, also when a reorder tone
  or line noise (over -45 dBm0) follows it. The watchdog took any power on
  the line for the far modem's carrier, and the forward receiver could
  start a training on noise from the tones of the last real one it heard;
  the call went on for a minute of our 0x2R requests and ended
  `V90M_END_RETRAIN_FAILED`. Now only the far modem's signal (its AB, a
  training or data) holds the watchdog off. Simulation and own answerer
  only.
- HST, holding the back channel: when the far end grants our reversal
  (the LNA to our 0x1R) while a rate change is pending (the host's
  `v90m_retrain`, our upshift or downshift, a watchdog's request), we now
  switch at once and withdraw the change. The change used to block the
  switch until the 5 s watchdog took the forward channel back: 5 s with no
  data either way, a retrain counted, and `v90m_stats.reversals` one short
  of the far end's. Simulation and own answerer only.
- HST: an 0x3R announced but never carried out no longer unlocks the
  receiver at 2 s and turns into a retrain one rate down. The receiver
  stays armed past the pump's 4 s bound, which drops the change with no
  failure and no interruption of data (`test_answer_hst` `rev_stale_3r`,
  now in the default profile too). Its reported SNR is 0 outside training
  and data instead of the last stale figure. Simulation and own answerer
  only.
- V.92: the B1u check (48 data frames of ones, 8.7.1) takes more than 8 bad
  bits when every error falls in its first 3 data frames and the rest is
  clean. Not in a rate renegotiation. The cause of that initial burst is
  not yet known. Phil Pemberton, PR #20.
- V.34 data receiver (answering and calling V.34, V.90's and x2's V.34
  upstream; not K56flex, HST, training or V.92's PCM upstream): the
  centring nudge no longer fights the timing loop. Every 1024 symbols it
  stepped the sampling instant to pull the equaliser taps' centre of
  gravity to the middle tap; on a line with an asymmetric response the taps
  settle off centre, the step pushed the same way each time, the timing
  loop pulled it back, and each step cost a burst of error (over a long
  call the bursts grew until one turned into a renegotiation or a
  retrain). In
  data mode the centroid is now held where it was at the first update, the
  correction spread over 1024 symbols. And after B1 a point whose error is
  over half the points' spacing no longer steers the carrier, so a small
  phase hit no longer grows through the outer points. Simulation, own
  answerer and recorded calls replayed open loop only. Will Sowerbutts,
  PR #22.
Fixed (V.42/MNP and the API):
- MNP: our attention (LN) sent again on each LNA with the wrong N(RA)
  counts toward `mnp.n400`, as its T401 retransmissions do. A far end that
  kept answering so held the link (and, for a break, the data) for ever.
- MNP on an HST call: a T401 that runs out while an attention holds our
  LTs (until the reversal or rate change is done, at most 12 s) counts no
  retry. With `mnp.n400` 2 or 3 the link ended inside a reversal.
- For a NULL endpoint `v90m_ec_tx_busy` and `v90m_ec_get_break` return 0
  and `v90m_ec_tx_idle` 1, the answers that end a wait on them (0.7.5:
  `V90M_EINVAL` from all three, which reads as yes), and
  `v90m_ec_get_break` 0 for a NULL `opt` or `len10ms`, the break kept.
  `v90m_ec_write`, `v90m_ec_read`, `v90m_async_write` and `v90m_async_read`
  return 0 for a NULL buffer; they read through it before.
- A build with `-DV42_MAX_N401` below 256 stops with an error: MNP's
  256-octet LTs (accepted whatever the build) did not fit its HDLC frames.
- V.42, originating side only: the detector accepts exactly 22 marks between
  the alternating E and C of the LAPM ADP (other gaps stay 8 to 16), as
  seen from a Conexant CX93001 / Oli'Net. Phil Pemberton, PR #19.
Fixed (tools and the build):
- rtp2rec: an RFC 4733 telephone-event (a DTMF digit) is no longer taken
  for an RFC 2198 redundant G.711 block. Digit 0 or 8 read as a PCMU or
  PCMA block and stopped the conversion ("both PCMU and PCMA").
- `v90m-replay`, `v90m-fields` and the scanners say when an input is
  longer than what they read; `v90m-replay`'s per-second difference counts
  no longer wrap every 120 s.
- `make` rebuilds the tools `make check` runs (rec_orig, rec_hst,
  bench_hst), the API test programs and the development archive's
  simulator objects when the headers they use change; `make check-deps`
  (part of `make check`) checks it.

The replay proof (742 runs: the 106 recorded calls in seven
configurations): the runs of four calls change, and the decided bits of
two more. The four, a U.S. Robotics 56K modem of 1998 answered in V.90:
the renegotiation our receiver begins about 21 s in waits for the
caller's answer, which a recording replayed open loop does not hold,
where 0.7.5 completed it at once and repeated it every 1.1 s.
At V.90 9.6.1's limit, some 6 s later, three of them end as lost; the
fourth, whose caller sends an S of its own in that time, retrains. The
two: their decided bits end two bits sooner at a retrain, where 9.4.1's
limit is now checked first. PR #22 changes only what six calls print, in
every configuration (ab_cc_v34, ab_cl_v34, x2r1 to x2r4: the V.34
upstream's SNR and mse within 0.8 dB, its carrier loop's frequency, and
in x2r3 the LAPM error count at the 22 s status line, 4 for 9); their
decided bits and exit codes are unchanged. Every other run is identical.

Added (tools):
- `tools/burst-sweep.sh` (development only, not in check): the V.34
  upstream receiver's bursts over SNR, echo, alignment and noise sequence,
  at the rate V.34's rule gives and a step past it. Its finding (the burst
  at 35 dB line B saw, 0.8.0 F13): none at the rule's rate in 4032 cells,
  so the cap explains it; no change in behaviour. `test_p34`'s `burst_cap`
  pins the worst cell.
- `v90m-replay -V` (V.90 not offered) and recordings up to 3 hours (a
  linear one: 259 MB, read into memory of its own size; the buffer was a
  static 24 MiB), Will Sowerbutts, from his voip-fixes; here the buffer is
  malloc'd, not his 256 MiB static.
- `v90m-replay -W` (Will Sowerbutts, from his voip-fixes; his `-L`, which
  here is K56flex's A-law): a host that is linear both ways
  (`v90m_process_linear`, as audiosocket-modem behind Asterisk's
  AudioSocket), for a linear receive recording; its sent
  codewords are what reached the line. Without it the replay ran the modem
  as a codec host (`v90m_process_lin_rx`), and a recording of a Courier's
  call through a Grandstream HT802V2 retrained at 19.7 s where the call had
  not.
- `make cost-check`: every cost target counted on ARMv5 under qemu and
  compared with `test/golden/costs.txt`; a count more than 1 % over fails.
  No 0.7.x release ran the costs, and the V.42 regression below shipped
  unseen in 0.7.0 to 0.7.6. `make cost-v92a`: the answering V.92 modem's
  data mode, through the API (asked for by the 0.6.0 audit).
- A packet bearer's faults in simulation (`sim/impair`): lost, late and
  duplicated packets, clock slips (+-100 ppm as a sample dropped or
  repeated every 1.25 s), clock jerks, lateness spikes re-timed past a
  threshold, a jitter buffer that underruns and re-centres, and named
  profiles of real gear (Grandstream HT802v2's hourly SNTP jerk and its
  packet lost at each RTP sequence wrap; an AudioCodes-style gateway that
  re-times its playout past 35 ms, moving the echo); `sim/bert`, the O.150
  2^15 - 1 sequence with a checker that finds it by itself. New tests on
  them, two of this library's modems through the public API
  (`test/callpair.h`): `test_rideout`, 10 to 60 ms of fill (zero or comfort
  noise, the packet lost or played late) in data mode of V.32bis, V.22bis,
  V.34 and V.90, heard by either end; `test_bearer`, every profile through
  60 s of data mode; `test_impair`. `make bearer-soak` (900 s a profile,
  the HT802v2 events at their own times) and `make ber-long` (10^6 bits
  each way of each modulation over noise, echo and a +-25 ppm clock, never
  losing lock) are not in `make check`. What they found is in
  docs/limits.md, "A packet bearer's faults": the failures are listed in
  the tests as expected (an unexpected pass fails the test, so that a fix
  updates the list). The late packet's V.34 and V.90-upstream cases are
  fixed by 0.7.7's frame watch, and `test_rideout` lists none; the others
  are not fixed in this version.
- `tools/ab-run.sh`: two builds (a program, a build directory, or `git:REF`
  built from `git archive`) run alternately over the same seeds and fault
  profiles (`build/bearer-trial`), each arm's pass rate with its 95 %
  interval, the trials where they differ and McNemar's exact p.
- `tools/g711_path.py`: from one capture or two, whether an RTP stream's
  G.711 payload passed a path octet for octet (sequence gaps, payload type
  changes, RFC 2198, comfort noise in place of audio, the law, slips);
  `--self-test` with negative controls (`make check` runs it).

Faster (output identical, bit for bit; ARMv5 instructions counted under
qemu, M a second of line in data mode, 0.7.5 -> 0.8.0):
- V.42 per endpoint at 56 kbit/s both ways: no compression 7.26 -> 6.02,
  V.42bis 11.13 -> 9.89, V.44 11.53 -> 10.29. 0.7.0's MNP and HST work had
  made them 39 / 23 / 22 % dearer than 0.6.0's 5.21 / 9.08 / 9.48 (a link
  test, a protocol test and an out-of-line receive step on every bit);
  LAPM now takes a fast path past them, the protocol tested first so that
  MNP on HST pays nothing for it.
- x2 answering 56.70 -> 55.25; with V.42, 32000 / 56000: no compression
  60.04 -> 57.99 / 63.04 -> 60.82, V.42bis 70.39 -> 68.35 / 78.72 ->
  76.51, V.44 90.40 -> 88.35 / 110.32 -> 108.10. Still one x2 call per
  box.
- V.90 answering 31.36 -> 30.74; V.34 answering 33.39 -> 31.80; K56flex
  answering 32.11 -> 31.52, a client that ignores our MP 58.58 -> 57.22; V.92
  answering 29.16 -> 28.97 (with the new watch on its upstream decisions,
  +0.52, above).
- V.90 calling 46.96 / 50.94 -> 46.87 / 50.81 (0 / 100 ppm); V.92 calling
  62.11 / 66.52 -> 60.17 / 64.59. Bell 103 / 212A unchanged (9.88 /
  4.73; 212A is 1.5 % over 0.6.0's since 0.7.1).
- HST holding the forward channel 14.58 -> 13.48, the back channel 29.42
  -> 28.32.
- How: 64-bit software divisions done in 32 bits where the numerator or
  the divisor fits (`div_s64_u32`, `divrcp_rcp`), G.711 encoding and V.92's
  Table 1 search by segment instead of binary search, V.92's division by
  three skipping zero words, V.42's fast paths, and MNP's HST attention
  skipped when it has nothing to do. Each replaced expression was checked
  against the old one exhaustively or on wide random inputs, and the
  golden outputs, the 742 replays and the bench hashes are unchanged.

Refactored (no change in behaviour; every output byte-identical):
duplicated code of 0.7.x in one place each (the SNR-to-rate rule, Phase
2's RTDEd measure, HST's receiver disarm and code clamp, V.42's frame
sizes, helpers and break hand-up, the recording reader of the tools);
MNP's part of the V.42 endpoint in `v42/v42_mnp.c`; the calling side's
longest functions (`orig_tick`, `v92d_tick`) split by phase.

Documentation: an HST section in docs/answering.md; each modulation's
retrain limit as the code has it; MNP's bounded and unbounded waits and its
unverified mode 2 FCS; `echo_delay`'s bound; the CPU figures counted again
(README, docs/limits.md, with the history of the regressions).

x2 answering (the clean-room gap spec of 2026-11-30, line C of the 0.8.0
plan). Simulation and own answerer only, apart from what is said:
- Added `v90m_get_x2` (`v90m_x2`): whether x2 was offered, the client's
  marker, the retrains (the client's and ours), our record's words, the
  index of the client's latest MP and its upstream rate. Its other fields
  are filled by later steps of 0.8.
- Added `V90M_OPT_X2_SERVER_RETRAIN` (0x400000, off by default): our
  upstream lost in x2 data mode starts our retrain instead of ending the
  call `V90M_END_LOST`.
- Changed: the x2 client's retrain (its Tone A, in data mode or in its rate
  change) is answered (spec X1): x2's own Phase 2 exchange (Tone B, the
  reversals, our L1, its marker 0x69 on 2400 Hz), then Phases 3 and 4 as
  at the start-up; data again some 8.3 s after its Tone A. 0.7.x ended the
  call within 70 ms (`V90M_END_RETRAIN_FAILED`). A client whose Tone A
  never reverses, or whose marker is not 0x69, still ends with
  `V90M_END_RETRAIN_FAILED`, now some 2.1 s after its tone (no reversal) or
  at the marker. On the emulated Courier the exchange completes, and the
  call comes back to data when the emulator's scheduling step leaves the
  Courier's B1 intact (`COURIER_TICK_MS=3`; at the harness's default 5 a
  burst of the emulator's own falls on it: `docs/limits.md`).
- Changed: an x2 rate change whose B1 is more than 1 in 8 wrong starts our
  retrain (as V.34's since 0.7.5), not the end (`V90M_END_X2_FAILED`); a
  client that sent HDLC flags in it (D-Modem's before its PR #249) gets
  data again at the start-up's rate.
- Two retrains a call, either side's; one more ends it with
  `V90M_END_RETRAIN_FAILED`, and `v90m_data_end` says "retrains" in the
  stage it was due (`reneg_b1` for a bad B1). `v90m_data_end` now reports
  x2 calls (it read all 0 for them): data mode, the client's rate change by
  its stage, or a retrain's phase (its exchange as Phase 2).
  `v90m_get_restarts` counts the client's retrains as the far end's and
  ours as rx_errors (a bad B1) or rx_lost (the option).
- `v90m_diag.phase` reads `V90M_PHASE_PHASE2` during an x2 retrain's
  exchange; a new error `X2D_ERR_RETRAINS` (one past the limit).
- Added `V90M_OPT_X2_UP31200` (0x8000000, off): our x2 record `F37C 7FFF
  0000` lets the client send 31200 upstream (N 13; spec X2). Without it the
  record stays `F33C 7FFF 0000` (28800), as 0.7.x; its word 0 is now built
  from its fields (spec X2), and `max_up_bps` below 31200 lowers it. The
  upstream taken is the highest of the client's mask our record allows.
  On the emulated Courier the rate change to 31200 fails (docs/limits.md).
- x2 INFO0a keeps bit 23 (max_sr_diff 4) with CME, as 0.7.x: in x2's
  reading bit 23 is symmetric x2, which we do not have, but the U.S.
  Robotics client needs 23 or 24 only, and a change would reach every V.34
  caller of an x2 port; a marker that does not choose our PCM direction
  is not taken for x2 and the call goes on as V.34 (spec 3.2, X6).
- Added `V90M_OPT_X2_ALAW` (0x2000000, off, experimental): x2 offered on
  an A-law line (spec X4): INFO0a bit 21 too, Phase 2 and a retrain's
  exchange in A-law, every other octet the mu-law-domain one XOR 0x2A;
  `v90m_x2.law` 1. Without it nothing changes on an A-law line (x2 not
  offered). `v90m-replay -A` sets it. No A-law x2 client is known.
- `max_down_bps` stays advisory for x2: a client's MP asking above it is
  served and counted in `v90m_x2.cap_ignored`. Word 1 is not used as a
  cap: the emulated Courier ignores it and retrains when served an index
  outside it, also with our retrain answering (docs/history/x2-facts.md
  "Our record's word 1").
- No public struct changes size; `v90m_mem_size()` is unchanged (the x2
  engine grows inside the answerer's union, which V.92's engine sizes).
## 0.7.7 (2026-12-01)

A fix for V.34 calls over a packet bearer (VoIP), found by the 0.8.0
robustness tests. The ABI of 0.7.6 kept: no struct changes size,
`v90m_mem_size()` unchanged (x86-64 106320); one enum value added.
Simulation and own answerer only.

Fixed:
- V.34 calls (either end) and V.90 calls (our receiver of the caller's
  upstream) no longer go on with their data silently wrong after the
  stream moves by whole symbols. On a packet bearer that happens when a
  late packet is played after the fill (silence or comfort noise) that was
  played in its place, or when the gateway's clock jumps: Grandstream's
  HT802v2 does that at its hourly time sync. Our V.34 receiver then counted
  its data frames out of step with the far modem's: the call stayed up and
  data kept moving, but 5 to 40 % of the bits were wrong for the rest of
  the call, and nothing noticed. With error control that showed as
  throughput collapsing under retransmissions. The receiver now watches
  whether the far modem's frames and its own still agree, using the bit
  inversions V.34 sends for that purpose, and when they do not (within
  about 2.6 s) it retrains, which starts the frames again. In our tests
  every such case is back to error-free data, and a clean line, a noisy
  one and a lost packet whose timing was kept did not trigger it. That it
  does not fire falsely is shown in simulation only (white
  noise, some 1.2 million windows of the watch, never the two in a row it
  takes; at worst about 2 in 1000 single windows, on lines already too
  noisy for their rate). Our recordings of real calls end when error
  control comes up, so they hold too little data mode to show it either
  way, and bursty real-line noise is untested: log the restarts' cause and
  look out for `rx_frames`.

Added:
- `V90M_CAUSE_RX_FRAMES` ("rx_frames"), appended to `v90m_cause`: the
  cause `v90m_get_restarts` reports for such a retrain (not to be confused
  with V.42's frame counter `v90m_ec_status.rx_frames`). A host that logs
  restarts sees it; a call that ends because one more retrain was past the
  limit reports it as `v90m_restarts.last` with `V90M_STOP_RETRAINS`, as
  for the other causes.

Changed, behaviour: on a V.34 or V.90 call whose stream moved by whole
symbols, a retrain (some 3 to 7 s without data) where there was none.
x2 and K56flex share the receiver but have no retrain; they behave as
before.

## 0.7.6 (2026-11-30)

Two fixes found by replaying Gough Lui's public modem recordings (used with
his permission). The ABI of 0.7.5 kept: no struct changes size,
`v90m_mem_size()` unchanged (x86-64 106320).

Fixed:
- K56flex: a client whose MP is of V.34's type 1 (the longer MP with
  precoding coefficients) now gets to data mode. Our receiver kept room for
  192 bits and tried an MP only at the next frame's sync, by which time a
  type-1 MP (188 bits, which a Rockwell client sends every 192 bits) had
  been thrown away, so the call always ended in Phase 4 with no MP heard.
  A type-1 MP is now tried as soon as its last word is in. The precoding
  coefficients it carries are not used: K56flex has no V.34 downstream to
  precode. The Rockwell client in Gough's K56flex call sends type 1 whatever
  our MP asks.
- V.8: a caller whose carrier stops a little before the end of its CJ (the
  three zero octets that end V.8) is now heard. We sent JM for our full 5 s
  while such a caller was already waiting in Phase 2, so the call failed.
  V.8 8.2.3 says: "In the case that CJ is not correctly received, other
  criteria may be used to terminate transmission of JM, such as detection
  of sigC corresponding to the selected modulation mode, or the absence of
  CM for a suitably long period of time." Two zero octets are a CJ that was
  not received correctly: the CM is already over there, and the caller is
  silent for 75 ms before its next signal, so we act within about 12 ms. Two
  zero octets followed by the caller's carrier going away now count as CJ:
  either before a third octet, or within 10 ms of a third octet that was
  spoiled in the way a carrier ending inside it spoils it. A caller still
  sending CM, in noise and echo, is not taken for a CJ (tests). After a
  caller has stopped without any CJ, echo and noise near our squelch can
  end our JM early; that is harmless, as a JM that runs out also goes on to
  Phase 2. One of Gough's 47 callers cut its CJ short (a Conexant HSFi soft
  modem); with the fix V.8 ends 3.7 s sooner in its replay and Phase 2
  completes.

Changed, behaviour: none (742 replays identical).

## 0.7.5 (2026-11-28)

Fixes for calls from an Agere modem behind a FRITZ!Box (A-law, a 261 ms
round trip; 2026-11-28), and a report of how a V.34 or V.90 call ended.
The ABI of 0.7.4 kept: no struct changes size, `v90m_mem_size()`
unchanged (x86-64 106320, 32-bit ARM 106016), the SONAME stays
`libv90modem.so.0.7`. The retrain fix is shown on the replays of three
real calls; the renegotiation fix in simulation only (docs/limits.md).

Fixed:
- A caller's retrain request in V.90 Phase 4 is answered. The caller sends
  Tone A with its 1800 Hz guard tone, the guard 1 dB louder than Tone A as
  V.34 10.1.2.1 says, so Tone A is only 44 % of the power; we listened for
  more than half and never heard it, kept sending MP, and the caller hung up
  after 32 s. Tone A now counts with its guard tone beside it (Tone A over
  30 % and the two over 80 % of the power, for more than 50 ms). This is
  the same watch for V.92, for x2's client retrain and for V.34 when we are
  the calling side (also when a V.90 caller picks V.34); Tone B, which has
  no guard tone, is listened for as before.
- V.90 Phase 4 has one time limit, counted from the caller's INFO1a: B1
  within 15 s plus five round trips, as V.90 9.4.1 says, and our retrain
  when it runs out. 0.7.4 allowed 15 s in each state of Phase 4 and then
  ended the call; with a caller that gave up early that came to about 36 s.
- A rate renegotiation no longer loses the call when our receiver has got
  worse. In a renegotiation the far end begins, our MP offers our receive
  direction no more than the far end's own training there supports (V.34;
  for V.90 the upstream), never more than before; and a B1 that cannot be
  decoded in a renegotiation starts a retrain of ours instead of ending the
  call. 0.7.4 offered the rate measured at the start-up, the far end sent
  B1 at it, and we hung up as "lost" while it was still sending.

Added:
- `v90m_get_data_end` and `v90m_data_end`: how a call that reached data
  mode ended, for the log. Which check fired (`v90m_stop`: our receiver's
  signal watch, a bad B1, no rate, a cleardown either way, too many
  retrains, a failed retrain, other), where (`v90m_stage`: data mode, the
  parts of a renegotiation, a retrain and its phase), and in a
  renegotiation who began it, how far in, which directions had data again,
  the rates asked and offered; the receiver's SNR and level and how long
  the signal had been missing. `v90m_stop_name`, `v90m_stage_name`.
  Answering V.34 and V.90, calling V.34 (docs/api.md, "How a call ended
  after data mode").

Changed, behaviour:
- Replays: six private recordings now retrain at V.90's Phase 4 limit
  where 0.7.4 waited longer for a caller that never answered (open-loop
  replays), and one now retrains where a bad B1 in a renegotiation ended
  it. The guard tone watch changed none of the 106.

Added (tools):
- `v90m-replay -V` (V.90 not offered); recordings up to 3 hours.

## 0.7.4 (2026-11-27)

V.92 Quick Connect for the answering side, and an ACK(1) fix in V.8bis.
The ABI of 0.7.3 kept: no struct changes size, `v90m_mem_size()` unchanged
(x86-64 106320, 32-bit ARM 106016), `V90M_MEM_SIZE` 110592, the SONAME stays
`libv90modem.so.0.7`. Quick Connect was tried in simulation and live against
BinModem on a local test server: 30 of 30 QC requests accepted, and short
Phase 2 on every call that had a PCM-upstream memo (19 of 19), including A-law
([docs/history/qc-live.md](docs/history/qc-live.md)). Other V.92 clients
(U.S. Robotics 5686, Conexant) are not yet tested live; a 5686 is known
from recordings to send the QC1a, how it answers our QCA1d, QTS and ANSpcm
is not.

Added:
- V.92 Quick Connect, answering (V.92 9.2.4.1, 9.2.4.3; docs/answering.md,
  "V.92 Quick Connect"). With `V90M_MOD_V90` and `V90M_MOD_V92` on, a QC1a
  heard during our answer tone ends V.8 at once and is answered with QCA1d,
  75 ms of silence, QTS and ANSpcm; the caller's TONEq (980 Hz, at least
  100 ms) takes the call to Phase 2, and with none within 2 s of QCA1d's end
  ANSam begins again and V.8 goes on as for any caller. ANSpcm's level is the
  nearest of -9.5, -12, -15 and -18 dBm0 to our Phase 2 power, lowered while
  above the maximum our INFO0d advertises. The data frame grid starts at
  QTS and is kept through retrains. V.42's ODP / ADP is bypassed when both P
  bits are set (9.2.5). A caller that sends no QC1a is answered as in 0.7.3.
- Short Phase 2 (9.4.1) for the digital modem after Quick Connect (INFO0d
  bit 26 only in such calls): Table 18 (PCM upstream) and Table 19 (V.34
  upstream, with its carrier in bit 33, now read from INFO1a), no probing and
  no INFO1d, and a recovery to the full Phase 2 after 2500 ms with no Tone A
  reversal or no INFO1a we can serve. The call's first start-up after a
  TONEq that does not reach data mode keeps PCM upstream on offer once.
- `v90m_get_qc` and `v90m_qc`: what Quick Connect did in the call (QC1a
  heard and its UQTS and P bit, accepted, the ANSpcm level, the TONEq time,
  the fallback, the ODP bypass, short Phase 2, and whether V.8bis
  acknowledged an MS for V.8). Ten ints, a struct and a function of their
  own as `v90m_get_k56` (docs/api.md, "Quick Connect").
- `V90M_OPT_NO_QC` (0x100000, off by default): a QC1a is not taken and the
  call starts with V.8 as in 0.7.3. `v90m-replay -Q` is the same for a
  replay.
- `make qc-scan RECS=<dir>`: V.92's QC1a in recordings (a hit is not an
  error). `make v8bis-scan RECS=<dir>`: V.8bis frames in recordings,
  classified, and the MSs for V.8 that ask for ACK(1). The `qc:` line of
  `v90m-replay`: what Quick Connect did in the replayed call, printed when a
  QC1a was heard and the run could take it (`-9` without `-Q`).

Changed, behaviour:
- V.8bis, answering with `V90M_MOD_K56`: an MS that carries no K56flex block,
  chooses data with V.8 to follow and asks for ACK(1) now gets ACK(1), 180 ms
  after the MS (V.8bis 9.7, 9.9.1), and V.8 follows as after an agreed call.
  0.7.3 sent nothing and went on at the MS's end. ANSam comes at about
  3.46 s, about 0.47 s later than with 0.7.3, against 3.807 s for a caller
  that sent no MS. Every other message is answered as before, and our CL
  is unchanged. Neither the fixtures nor the 106 private recordings hold a
  V.8bis frame, so no replay or bench hash moved.
- A V.92 caller that sends a QC1a, with `V90M_MOD_V92` on, is now answered
  with Quick Connect (above) where 0.7.3 answered it with V.8: its call
  starts in a different way, and a replay of a recording of such a call
  (two of the fixtures, about half of the private recordings, all of them
  replayed with `-Q`) differs from the recording once Quick Connect is
  taken. `V90M_OPT_NO_QC` gives 0.7.3's start back. Callers that send no
  QC1a, and calls without `V90M_MOD_V92`, are byte for byte as in 0.7.3.
- Quick Connect's short Phase 1 is shown as `V90M_PHASE_V8` in
  `v90m_get_diag`: the public phase list is unchanged.

Not changed: QC2a (a Quick Connect request in V.8bis), QC1d, modem-on-hold
(a QC1a with WXYZ 1111 is ignored), Quick Connect for the calling side, and
our V.8bis CL.

Tests and tools: `test_qcsig`, `test_qca`, `test_qc1a`, `test_p2_qc`,
`test_answer_qc`, `v90/test_txalign`, `api/test_qc`, and `test_v8bis`'s
cases for an MS for V.8; the simulated QC caller (`sim/qca`, `sim/v8bisc`)
and the Quick Connect facts (`docs/history/qc-facts.md`); `tools/gen_anspcm.py`
for the ANSpcm tables (2408 entries, checked against the V.92 text).

## 0.7.3 (2026-11-26)

HST fixes from a public recording of a real call (a Courier V.Everything
calling a Courier I-Modem at 16800 HST, Retrocet 2024; docs/history/
hst-facts.md, section `Recordings`). The ABI of 0.7.2 kept: no struct
changes size, `v90m_mem_size()` unchanged (x86-64 106320, 32-bit ARM
106016), the SONAME stays `libv90modem.so.0.7`. Simulation and the
recording's measured figures only; no real HST modem has called us.

Changed, behaviour (HST calls only, `V90M_MOD_HST` offered and linked):
- MNP on HST: an LN with the N(SA) of the last one taken but a new
  attention code is now a new attention, acted on and acknowledged. The
  recorded Courier sent its upshifts 0x35, 0x36 and 0x37 all with N(SA) 1;
  0.7.2 took the second and third for repeats (an LNA, no switch). The same
  code again is still a repeat, until the state it asked for has changed
  another way (our own LN acknowledged, a reversal, a retrain or switch to
  another rate): then it is a new request too. Off HST nothing changes.
- The forward receiver starts on a short AB: 16 ms of it, then its end (a
  Courier's AB is 72 symbols, 30 ms), besides 40 ms as before. It reaches
  data on the recorded Courier's training (AB 72, CD 8, TRN 192, the
  scrambler carried on from AB and CD) at 9600 to 14400; 0.7.2 never
  started on it. Longer ABs (ours, V.17's) start at 40 ms as before, to the
  sample.
- The back receivers (and so `ANS_HST_WAIT`'s detector): their gain before
  a carrier is set for -8 dBm0 (-20 before), and what their matched filter
  holds from before the carrier is taken to the carrier's gain when it
  comes. A caller louder than -20 dBm0 (the recorded one: -12) failed its
  first acquisition more often than not; on the recording the first lock
  came 1.20 s after the back channel's start, now 0.39 s, at any level.
  No earlier test output, replay or bench hash changes. In `make
  hst-wsize` the latest detection of one 300 bit/s line (levels, the
  caller 300 ms late) came 470 ms later (1510 ms), still within the
  2000 ms cap with 490 ms of slack; W stays 650 ms (to 2000 on energy),
  every line, the Courier's short preamble added, keeping 100 ms
  (docs/limits.md).

Not changed (for 0.8.0, docs/history/hst-facts.md):
- Our own forward training (180 + 72 + 3096 or 200, the scrambler from
  zero): the recorded one is shorter, but a Courier's tolerance of ours is
  unknown.
- 16800: still not offered (rates mask 0x7C); the recorded Couriers
  offered it (0xFC) but its set cannot be measured through the recording.
- The recorded start-up (V.8, V.22bis, a V.42 XID carrying a USR "HST"
  set, a DM, then HST with no LR) is not followed: such a caller gets a
  V.22bis LAPM call from us, as in 0.7.0.

Tests and tools: `sim/mnppeer` `ln_nsa_fixed`; `sim/hstcall`
`ln_nsa_fixed`, `bpre_syms`, `courier_train` (`hc_ftx_courier`); new cases
test_ec_hst `attn_same_nsa`, test_hstcall `fwd_to_ours` (the Courier's
training), test_hst_det `courier`, test_answer_hst `courier`; `hst-scan
-f` reports a short AB's real start.

## 0.7.2 (2026-11-26)

Changed, behaviour (answering with `V90M_MOD_K56` only):
- Our V.8bis CL now offers K56flex versions 1 and 2 (the NS block's version
  octet 0x43; 0x42, version 2 alone, before). A client that can do version
  2 still selects it and gets the call it got before; SM56 echoes 0x03 and
  is acknowledged as before. The CL is one bit longer on the line (its FCS
  stuffs one more zero), so everything after it comes 3.3 ms later.
- A client that selects version 1 (an early WebTV Plus, whose pump knows
  version 1 alone and which dropped our 0x42 CL without a word) is now
  declined with V.8bis NAK(3) and answered as without K56flex (V.8, then
  V.90 or V.34, as it got before 0.7.2). Our K56flex start-up is version
  2's; what version 1 differs in on the line is not known. Such a client
  now hears our answer tone about 0.39 s sooner (3.420 s later than without K56flex,
  on the agreed timing, against 3.807 s when it sent no MS).
- Simulation only (and SM56 under emulation against 0x43): the WebTV Plus's
  answer to NAK(3) is expected, from the disassembly of its controller
  (V1.101), to be V.8 as before; no live call has been made.

Added, the API (the ABI of 0.7.1 kept: no struct changes size, the SONAME
stays `libv90modem.so.0.7`):
- `v90m_get_k56(m, &k)` fills a new `v90m_k56`: the versions our CL offered
  (`offered`, a mask), whether the client's MS selected K56flex
  (`exchanged`), the version it chose (`chosen`: 0 none, 1, 2), and whether
  we declined (`declined`) or acknowledged (`agreed`) it. Kept after the end
  until `v90m_reset`. Simulation only.
- `V90M_OPT_K56_V2_ONLY` (0x20000, an option bit in `.modulations`, off by
  default): 0.7.1's exchange, the 0x42 CL and every selection acknowledged.
- `V90M_OPT_K56_V1` (0x40000, off by default, **experimental**): a
  version-1 selection is acknowledged and our version-2 start-up runs; for a
  test number, it may fail in training (`V90M_END_K56_FAILED`).
- `v90m_mem_size()` unchanged on every pinned target (x86-64 106320, 32-bit
  ARM 106016; i386 105860): the report is one octet that was the
  agreement flag's.
- Tools: `v90m-replay -K` (0.7.1's CL, for calls 0.7.1 answered; the
  replay proof's K56flex sets use it) and `-1` (`V90M_OPT_K56_V1`).

## 0.7.1 (2026-11-26)

Added, the API (the ABI of 0.7.0 kept: no struct changes size, the SONAME
stays `libv90modem.so.0.7`, a program built against 0.7.0 runs on it):
- `v90m_get_restarts(m, &r)` fills a new `v90m_restarts`: of
  `v90m_stats.renegotiations` and `retrains`, those the far modem began
  (`reneg_far`, `retrain_far`) and ours (`reneg_ours`, `retrain_ours`, of
  them `retrain_host`, `v90m_retrain`'s), and the cause of the one begun
  last (`last`, a `v90m_cause`: the far end's, or ours for a step that
  failed or timed out, our receiver's errors, our receiver lost, the
  host's), whether it was a retrain, and where it began (`last_ms`, from
  the call's first sample). Either role, every modulation that has
  renegotiations or retrains (V.34, V.90, V.92, x2, K56flex, V.32bis,
  V.22bis calling, HST's 0x2R and 0x3R). `v90m_cause_name` names a cause for a
  log line. A host no longer has to guess that a renegotiation with the
  rates unchanged was the far end's (a WebTV box's own modem renegotiates
  every 22 s). Simulation and own answerer only.
- `v90m_mem_size()` and `v90m_ec_mem_size()` are unchanged on every
  pinned target (x86-64 106320 / 50448, 32-bit ARM 106016 / 50200): the
  answering modem's members are in a new order that takes the new counts
  (16 bytes) into what were holes between them. i386 Linux, not pinned,
  grows 16 bytes (105844 to 105860), under `V90M_MEM_SIZE` (unchanged).

Changed, behaviour: none. Every call is as in 0.7.0: the golden outputs,
the replay proof and the bench hashes are 0.7.0's (the new test lines
aside).

## 0.7.0 (2026-11-26)

Includes the changes of 0.6.2-rc1 (below: the opt-in V.34 transmit cap
with `v90m_get_v34_cap`, x2's plain JM after 2 s, the V.34 Phase 3/4 time
limits, `v90m_ec_tx_busy` and the closing flag); there was no final 0.6.2.

Tried against: simulated lines and callers (`sim/hstcall`, written from
the published facts, and `sim/mnppeer`) with this library's own answering
modem; the replay corpus of recorded calls (every recording identical
but the 15 that pull request #5's fix, below, changes);
and BinModem, a software HST modem, calling over SIP into a local test
server. No real HST modem (a U.S. Robotics Courier) has called it, and no
recorded HST call from one is in the corpus yet: live testing of HST
against a real Courier comes after this release, and what it finds is
fixed in 0.7.1.

Checked on x86-64 (`make golden`, the BinModem profile's tests, the
replay proof, the bench hashes); this release's all-platform verification
is GitHub CI's (gcc and clang on x86-64, UBSan, ARMv7 and big-endian
s390x under qemu, ARMv5 on the tag, a 32-bit Windows build). The local
port matrix (riscv64 included) and the CPU costs were not run for it.

Changed, the ABI: rebuild against the new header and link again.
- `v90m_stats` (`reversals`, appended), `v90m_ec_cfg` (`mnp`, appended)
  and `v90m_ec_status` (`protocol` and the MNP / HST fields, appended)
  grow, and `v90m_ec_cfg_default` writes the larger struct: a program
  built against 0.6 would be overrun by 0.7's library. The SONAME is
  `libv90modem.so.0.7` (the version's minor, as every 0.x); a program
  linked against `.so.0.6` does not load this one.
- `v90m_ec_mem_size()` is 50448 on x86-64 (49792 in 0.6.0; 50200 on
  32-bit ARM), under `V90M_EC_MEM_SIZE` (50 KiB, unchanged).
  `V90M_MEM_SIZE` and `v90m_mem_size()` are unchanged.

Changed, behaviour (all of it only where a host turns the new parts on;
with `V90M_MOD_HST` not offered and `mnp.enable` 0, the default, every
call is as in 0.6.2-rc1):
- Answering with HST offered and an MNP endpoint linked: a caller that
  sends neither CM nor AA (V.22bis, V.21, Bell 103 without V.8) hears our
  V.22bis or V.21 650 ms later than before, up to 2 s later while there
  is energy in the 250-500 Hz band (the wait for an HST back channel).
  Callers that send CM or AA are answered exactly as before.
- HST is not offered when `max_down_bps` is 1..4799 (under its lowest
  rate): the modem then answers as without `V90M_MOD_HST`, linked or not.
  From 4800 up the call opens at 9600 and takes the best agreed rate
  under the ceiling in the retrain after MNP's LRs; a plain MNP agreement
  (no HST rate in common) has no such retrain and stays at 9600.
- `v90m_destroy` and `v90m_reset` also end an HST link: call them before
  the memory of a modem in the caller's memory is reused.
- On an HST call: `v90m_retrain` holding the fast channel sends our short
  training, holding the back channel our MNP attention 0x2R at the rate
  in force; `v90m_cleardown` (after `v90m_ec_release` and
  `v90m_ec_tx_busy` 0) keeps the line 30 ms (fast channel) or 200 ms
  (back channel) for MNP's LD, then stops both carriers;
  `V90M_END_RETRAIN_FAILED` also ends an HST call whose retrains at the
  lowest agreed rate failed (3 within 10 s, or the 4th loss of data mode
  within 30 s). No HST call stays connected without the far modem's
  signal for more than 12 s (`V90M_END_LOST`); the far modem's LD ends it
  with `V90M_END_CLEARDOWN_FAR`.
- On an HST call, a retrain (0x2R) or change by marks (0x3R) our receiver
  asks for while our own reversal request (0x1R) still waits for its LNA
  waits at most 3 s: then it counts as a failed retrain (0x2R) or is
  dropped (0x3R). A caller that never acknowledges our 0x1R thus ends the
  call with `V90M_END_RETRAIN_FAILED` some 9 s an agreed rate after our
  first request, not after MNP's N400 x T401 (some 2 min at 450 bit/s)
  (docs/limits.md, "A request behind our own 0x1R").
- `v90m_ec_release` under MNP sends LD 255 and is `V90M_EC_DISCONNECTED`
  at once; wait for `v90m_ec_tx_busy` 0 before stopping the line.
- The host pattern for an HST call (link before the first sample, reset
  at `CONNECTED`, or feed from the first sample and never reset, not
  both): docs/error-control.md.

Added (simulation, own answerer, the replay corpus and BinModem as above):
- Answering role: HST, U.S. Robotics' asymmetric modem, as its answering
  side: `V90M_MOD_HST` (0x0400, not in the defaults; calling:
  `V90M_ENOTSUP`), offered only with an MNP endpoint linked by
  `v90m_ec_link_hst`; `V90M_CONN_HST`, `V90M_END_HST_FAILED`,
  `ANS_ERR_HST_LINK`, `ANS_ERR_HST_CARRIER`; channel reversals, rate
  changes by marks and retrains (include/v90modem.h, `V90M_MOD_HST`;
  docs/api.md).
- Error control: MNP (V.42 Annex A) in the endpoint, off by default
  (`v90m_ec_cfg.mnp`: `enable`, `k`, `n401`, `opt`, `framing`,
  `t401_min_ms`, `n400`); `v90m_ec_status.protocol` (`V90M_EC_PROTO_*`)
  and the MNP / HST fields; `v90m_ec_set_rates`. With MNP,
  `v90m_ec_tx_busy` also counts an LD owed.
- `v90m_stats.reversals` (appended): HST channel reversals, this call.

Fixed (from zagdrath's pull request #5, merged from 0.6.1's line):
- Answering role, V.90 (and wherever else S is found again after a silence:
  V.34, K56flex): the caller's S in answer to Jd was not taken
  when the line passes the two edges of the band unequally and the
  caller's clock had drifted about half a symbol during its silence. Its
  symbols then come out strong and weak in turn, and the weak ones kept
  setting the count of S back: Jd went on until `P34_ERR_NO_S2`
  (`V90M_END_FAILED`), on every call with a U.S. Robotics Courier
  V.Everything behind an FXS gateway (-51 ppm, 3 s of silence). A symbol
  now counts by itself, as before, or as a pair with the one before it.
  Seen on the recording `test/fixtures/usrc1.raw.xz`: Jd' and the DIL now
  follow 17 ms into the caller's S. On a live call through an AudioCodes
  MP-124E the Courier now connects at V.90, 49333 / 26400 (one short
  call so far): the first live connection with a USR Courier
  V.Everything. In the private replay corpus 15 recorded calls now take
  the caller's S at its start, in every flag set (HST's included), and the
  V.92 sets' diagnostics of 20 more change with them; the other test
  fixtures replay as before; `test_orig_v34`'s retrain by the caller
  takes its S one count sooner (SNR 31.3 to 31.4 dB in its output).
  Thanks to zagdrath.

Known limits (docs/limits.md, "HST (answering)"): the receive throughput
while the caller holds the fast channel is bounded by MNP's window (k 8
LTs of 64 octets by default) against the back channel's acknowledgements:
about half the line rate at 14400.

## 0.6.2-rc1 (2026-11-25)

A release candidate, for the ISP's WebTV calls: checked on x86-64 only
(`make golden`, the replay proof). The all-platform verification (ARMv5,
the port matrix, riscv64, Windows, the costs) is deferred to the final
0.6.2 or 0.7.0. The library's version is 0.6.2 (`v90m_version()`), its
SONAME `libv90modem.so.0.6`.

Added:
- Answering role, V.34 (and V.34 selected by a V.90 caller's INFO1a): an
  opt-in cap of our transmit rate at the caller's own projection for it,
  `V90M_OPT_V34_TX_CAP` (0x10000), an option bit in `v90m_cfg.modulations`
  (bits 16 and up are options, not modulations; the bit alone is
  `V90M_EINVAL`; ignored calling). Off by default: without it the modem
  behaves as 0.6.1. With it our MP's maximum transmit rate is the lower of
  `max_down_bps` and the caller's projection (INFO1c bits 30:33 for the
  symbol rate in use; INFO1a bits 30:33 of Table 11/V.90), at start-up
  and at every retrain. For a host that sets it per call, for a caller
  whose box has asked above its own projection and failed error control
  more than once (`docs/answering.md`). Why: WebTV boxes asked for 31200
  in their MP against their own INFO1c's 28800; a triage of one found
  error control failing in 7 calls of 7 when its MP asked above its
  projection and coming up in 12 of 12 (6 at 31200) at or below it. Not
  the default because a caller that projects below what it can do (as
  this library's own answerer does: 28800 against an MP offering 33600)
  would lose a step; of the 106 recorded calls only 6 reach a V.34 MP
  (plus x2b, a V.90 caller that selected V.34), none asked above its
  projection. `V90M_MEM_SIZE` and `v90m_mem_size()` are unchanged.
- `v90m_get_v34_cap(m, &c)` fills a new `v90m_v34_cap` (`proj_bps`,
  `ask_bps`, `capped`): answering V.34, our transmit direction, the
  caller's projection, its MP's ask (both bit/s, 0 = none) and whether the
  cap lowered our MP's offer; kept after the end until `v90m_reset`; all
  0 calling, on any other call and before V.34 training. The host's count of "asked above its own projection and
  error control failed" comes from these. A function and a struct of
  their own, as `v90m_get_diag`: `v90m_state`, `v90m_stats` and
  `v90m_diag` keep their size, and a program built against 0.6.0 or 0.6.1
  runs on 0.6.2's shared library (SONAME `libv90modem.so.0.6`).

Fixed:
- Answering role, x2 offered: a caller whose CM offers V.34 and no PCM got
  a JM whose carrier was inverted after every JM for the whole of V.8. A
  strict V.8 receiver (two WebTV boxes, hardware V.34 modems) never
  decoded it, went on sending CM and never sent CJ; we went on to Phase 2
  after 5 s and the call failed there (`P2N_ERR_INFO0`). 14 of 21 such
  live calls failed, none of 31 with a plain JM. The JM is now inverted
  only for its first 2 s (`V8A_X2_FLIP_MS`); the JMs that begin later are
  plain. An x2 client still sees the inverted JMs first (the live USR x2
  client sent CJ 0.773 s after the JM began; the recorded corpus 0.606 to
  0.641 s), and x2 is still offered in Phase 2. Non-x2 callers that did
  take the inversion live took 1.47 to 3.87 s; the plain JM helps them too.
  Simulation and the replay corpus: every recorded call identical.
- V.34, either role, our own sample path's delay unknown (`io_delay` -1):
  once the echo delay was found in Phase 3, the round trip used for the
  Phase 3 and 4 time limits was replaced by the round trip less that
  delay. Over a VoIP leg whose echo came back 150 ms late, the wait for the
  caller's S after our J fell from 796 to 645 ms while the caller's S began
  at 649 ms: five retrains and the call lost (WebTV). The limits now keep
  the whole round trip from Phase 2; only the far echo canceller's lag
  takes our own delay off, as before. A caller lost in Phase 3 or 4 is
  noticed up to one, two or three echo delays later. Simulation: a caller
  that sends S 470 ms after our J, our echo 150 ms late: data at the first
  training (four retrains, no data, before).
- V.42 (LAPM), either role, every modulation: `v90m_ec_tx_busy` read 0
  from the first bit of a frame's closing flag, 7 bits before the frame
  was out, against its contract (include/v90modem.h,
  docs/error-control.md). A host that stops the line the moment it reads 0
  (after `v90m_ec_release`, before `v90m_cleardown`) cut the DISC's
  closing flag, and the far end never took the DISC. It now stays 1 until
  the flag's last bit has gone. No bit on the line changes;
  `v90m_ec_mem_size()` is unchanged.

## 0.6.1 (2026-11-24)

Added:
- Start-up diagnostics, either role: `v90m_get_diag` fills a `v90m_diag`
  with the cause of the end in the engines' own words (`error`, named by
  `v90m_err_name`, e.g. `P2D_ERR_INFO1A`; 0 while the call goes on and
  after an orderly cleardown once data mode was reached), the furthest
  phase reached (`phase`, `v90m_phase`: tone, V.8, Phases 2 to 4, the
  start-up of the modulations without phases, data; a retrain does not
  take it back), the modulation chosen
  (`selected`, a `v90m_conn`: set from V.8's JM or the legacy detection as
  soon as it is chosen, whether or not training finishes, and then
  following the call to the modulation in force) and whether data mode
  was reached (`data_reached`). The start-up failed if, and only if, the
  call ended with `data_reached` 0. `v90m_phase_name` and
  `v90m_conn_name` give short names for a log line. Kept after the end
  until `v90m_reset`. The names are diagnostic text, not an enum: they do
  not change within 0.6.x; the numbers may. A struct and function of
  their own rather than fields appended to `v90m_state` or `v90m_stats`,
  so that a program built against 0.6.0 still runs on 0.6.1's shared
  library; `v90m_diag` keeps its size within 0.6 likewise.
  `V90M_MEM_SIZE` and `v90m_mem_size()` are unchanged. `make check` now
  fails when an engine's error has no name (`check-diag-names`).

Fixed:
- Answering role, V.90 and V.92: a caller that lost our INFO1d and started
  Phase 2 over with INFO0a (seen on a call to an ISP) failed the call with
  `P2D_ERR_INFO1A`. We now answer as V.90 9.2.1.2.1 asks: INFO0d with bit 28
  set, then Tone B, and Phase 2 goes on; the same for INFO0a while we wait
  for the second Tone A phase reversal. Two such restarts per Phase 2; a
  third INFO0a is ignored, as every one was before. An INFO1a always wins
  over an INFO0a that its first bits would make. Simulation and own
  answerer only.

Build:
- The cross-built API test programs (`make test-api-arm`, `check-arm`) are
  linked again when `libv90modem.a` or its `-dev` archive changes; they
  were left stale before. The libraries are still built once per run.
- `make check` also fails when a phase or modulation of the public enums
  has no name in `v90m_phase_name` / `v90m_conn_name`.

CPU (ARMv5, qemu instruction trace counts of the answering V.90 call through
the API, `bench_api.arm`, against 1c778a6, before the diagnostics): data
mode costs 72 k instructions more per second of line (31 981 009 to
32 053 009, +0.2 %; the diagnostics' tracking is skipped while data
moves); Phase 2 costs 224 k more per second (+4 %), start-up only.

## 0.6.0 (2026-11-24)

Security (V.92, calling role; no 0.5.x patch: upgrade to 0.6.0):
- The V.92 analogue modem's upstream encoder could be made to divide by
  zero or read out of bounds by the digital modem it calls.
  - Affected: 0.3.0, 0.4.0 and 0.5.0, since the V.92 analogue modem came
    in (eff5db5).
  - Exposed: only programs that enable V.92 when calling
    (`V90M_MOD_V92` with `V90M_ROLE_ORIGINATE`). V.92 is not in the
    default modulations, and the answering side is not affected.
- How: the upstream starts B1u and data as soon as a CPd acknowledges
  ours, while the downstream goes on decoding CPds until Ed. Every later
  CPd with a valid CRC replaced the stored one, whose map and filter the
  running encoder read at every symbol. With one such CPd, a broken or
  hostile server could:
  - set a modulus Mi of 0: a division by zero, and the host process dies
    (SIGFPE);
  - set a constellation index past the six sets: the encoder reads up to
    about 2.3 KB past the map, and transmits what it reads.
- Changed:
  - The encoder takes its own copies of the map and the filter, checked
    (`v92_map_check`, `v92_filt_check`), when it starts. A later CPd
    reaches neither.
  - A later CPd that names an upstream rate and fails those checks is
    refused, as a CPd whose CRC fails is.
- Behaviour change for such a CPd (no valid CPd is affected):
  - Before, the call ended with `V90M_END_FAILED` (in a retrain
    `V90M_END_RETRAIN_FAILED`; inside the calling modem `V90A_ERR_CPD`)
    when the upstream started on it. Now the CPd is ignored, and the call
    ends with the same public end code (inside, `V90A_ERR_PHASE4`) once
    Phase 4 has not reached B1d 20 s after INFO1a.
  - The caller goes on acknowledging after a refused CPd, so the upstream
    that CPd would have set up never starts: the call ends at that 20 s
    Phase 4 limit.
- During the 0.6.0 work, a trim of zero filter taps briefly cached
  lengths in the encoder that could read out of bounds if the filter
  changed under it. That was never released; the trim now works on the
  encoder's own copy.

An audit of the whole library, its fixes, and the same arithmetic in
fewer instructions. Rebuild against the new header and link again: the
SONAME is `libv90modem.so.0.6`, and `V90M_MEM_SIZE` is smaller.

For a program, in short (each in detail below):
- End codes: answering, a connection lost in data mode ends with
  `V90M_END_LOST` (it gave `V90M_END_FAILED`, which now means only that no
  connection was made); a retrain past the limit or one that fails with
  `V90M_END_RETRAIN_FAILED`, and V.8 with nothing in common with
  `V90M_END_NO_COMMON`, as on the calling side. The calling side's V.34
  gives `V90M_END_RETRAIN_FAILED` where it gave `V90M_END_LOST`.
  docs/calling.md now says which end code a far-end hang-up gives.
- Callbacks: `v90m_reset` from a callback of the same modem is
  `V90M_ESTATE`; `v90m_destroy` from one takes effect at the end of the
  sample.
- NULL: every function checks its object; only the four per-bit
  functions do not.
- Ranges: `tx_level` above `V90M_TX_LEVEL_MAX` (16384), x2 / K56flex
  `max_up_bps` 1..2399 and every `v90m_ec_cfg` field outside its range are
  `V90M_EINVAL`; answering Bell 212A without V.22 is `V90M_ENOTSUP`.
- Memory: `V90M_MEM_SIZE` 108 KiB (120), `v90m_mem_size()` 106320 on
  x86-64 (118824), 106016 on ARMv5 (118512).
- Bounds: every wait of a call is bounded (Phase 2 and its retrains,
  V.22bis's S1, V.92's cleardown, LAPM's recoveries with `n400`), and
  long calls no longer overflow a clock (docs/limits.md, "Bounds and
  clocks").
- K56flex answering decodes a client that ignores our MP and sends x2's
  upstream (it cost the call before), at about x2's CPU.
- Start-stop (`v90m_async_*`): the queues hold all 512 octets (511
  before).

What has been shown:
- The replay proof: the 106 recorded real calls replayed in six
  configurations (636 runs) against 0.5.0's tool. 102 runs differ, and
  every difference is one a change below explains (the end codes, the
  upstream frames held at S delivered, the click blanking in the
  recordings' last 72 ms, SUVd between repeated CPds after our transmit
  left the recording, the end-of-call summary's renegotiations and the
  SNR and round trip kept after the call); the other 534 are identical,
  data included
  (`docs/history/audit-0.6.md`, "Replay proof against v0.5.0").
- Every refactor and every CPU change below was proven byte-identical:
  every test program's output (golden files), the 636 replays and the
  benches' hashes unchanged, under UBSan, and on armv7hf and big-endian
  aarch64 against the host (`make verify`, at every commit).
- The port matrix passed at the release proof: 15 targets, each printing
  what host gcc prints, program by program (229 programs; the whole
  suites on host gcc, ARMv5 uClibc, s390x and riscv64, 219 on the rest):
  x86-64 and i686, aarch64 and big-endian aarch64, ARMv7 hard-float,
  ARMv5, riscv64, s390x, ppc, ppc64, mips, mipsel and m68k (big-endian
  ones among them), Windows (mingw, under wine) and clang. The ARMv5 and
  m68k runs differ only where their C library's printf rounds up.
- Not shown: the calling side against a real modem or server (still
  simulation and our own answerer only); K56flex against a real modem.

Added (tools):
- `v90m-replay -s SAMPLE` starts the modem at that sample of the recording
  (0-based) with no search for the answer tone and no silence assumed before
  it, for recordings that begin at the answer tone; the times in the report
  stay the recording's. With `-k`, `-s` skips the alignment after V.8bis.
  `-l` takes a decimal level such as `-14.4` (to 0.01 dB; whole numbers give
  the level they always did). A bad `-l` or `-s` value prints the usage and
  exits 2: values the old `-l` read through `atoi` as something (`abc` as 0,
  `1e3` as 1) are now rejected. Without `-s` the run is unchanged.
  `test/fixtures/replay-opts.sh` tests both (part of `make test-fixtures`).
- `v90m-replay -r RMS` sets the transmit level as the rms itself (1..16384),
  the `tx_level_rms` a recording's sidecar gives: no `-l` reaches 3000
  exactly, and a replay at a level a step away differs from the recording
  within seconds. Of `-l` and `-r` the last one given holds. Tested in
  `test/fixtures/replay-opts.sh`.
- `v90m-replay -B` offers Bell 103 and Bell 212A as well, as a host may
  (nsdiald's sidecar lists them): without it a recording of a caller
  without V.8 differs from 4 s into the V.22 wait, where the recording
  modem sent the Bell 212A answer tone. `-M` transmits mark only in data
  mode, so that "differs in 0" proves the recording modem sent nothing
  else. `-F` prints the caller's V.42 frames (time, length, address,
  control, type, FCS-16 or FCS-32 good or bad) from the bits the V.42
  endpoint receives. Without them the output is unchanged. Tested in
  `test/fixtures/replay-opts.sh` on a simulated V.34 call with V.42 on
  both sides (`rec_orig v34 OUT ec`, new).

Fixed (API, either role):
- A cleardown, ours (`v90m_cleardown`) or the far end's, no longer counts as
  a rate renegotiation: a call that ended by cleardown ended with
  `v90m_stats.renegotiations` 1 (data stopped while still connected). A
  data stop that is not a retrain counts as a renegotiation when data
  moves again, when it becomes a retrain, or when the call ends in it,
  whatever the end except a cleardown (ours or the far end's); in any
  engine. Real renegotiations (V.34, V.90, V.92, x2, K56flex) are counted
  as before, but a live reader sees the count at one of those moments, not
  at the stop.
- `v90m_stats.snr_db10` and `rtd` keep the last value measured while data
  moved (a retrain's figures are not kept), and give it after the end of
  the call, a cleardown's included, until `v90m_reset`; they read -1 only
  when none was measured in the call (they read -1 as soon as the call was
  over, so an end-of-call log carried none). While connected the engine's
  own figure is returned, in a retrain too; the kept value only where the
  engine has none (-1).

Changed (answering role; a host that matched on `V90M_END_FAILED` for a
dropped call should look at `V90M_END_LOST`):
- A connection lost in data mode (V.21, Bell 103, V.22, V.22bis, Bell 212A,
  V.32bis, V.34, V.90, V.92, x2) or in a rate renegotiation now ends with
  `V90M_END_LOST`; it gave `V90M_END_FAILED`, which now means only that no
  connection was made.
- V.90, V.92 and V.34: a retrain past the limit in a row (the fourth), or
  one that does not get back to data mode, ends with
  `V90M_END_RETRAIN_FAILED`, as on the calling side (it gave
  `V90M_END_FAILED`).
- V.8 with no modulation in common with the caller ends with
  `V90M_END_NO_COMMON`, as on the calling side (it gave `V90M_END_FAILED`).
- `v90m_state.retraining` is 0 during a rate renegotiation of V.34, x2 and
  K56flex, as it was for V.90 and V.92 (it was 1); `v90m_stats.renegotiations`
  now counts those renegotiations too. `retraining` is still 1 during a
  retrain, K56flex's included.
- `v90m_stats.echo_delay` is that of the engine running now: after a V.92
  retrain that withdrew PCM upstream, V.90's (it gave V.92's figure until
  V.90 data mode); during a retrain and after the end, the call's.
  Answering, after a V.90 retrain that settled on V.34, it is -1: V.34
  as the call's modem has no echo delay figure.
- Phase 2 is bounded whatever the caller does: one that repeats its INFO0
  (V.90, V.92, V.34, x2, K56flex) or, in V.90 and V.92, reverses Tone A
  once but never twice kept the answering modem in Phase 2 for as long as
  it went on. Now the exchange ends after 20 s (from its start, or from a
  restart V.34 counts), and V.90's recovery (9.2.1.2.3) is tried at most
  4 times. Above those, a backstop ends the call when V.90's or V.92's
  Phase 2 (a retrain's included) or V.34's lasts 30 s, or V.90's or
  V.92's Phases 3 and 4 last 60 s: `V90M_END_FAILED`, or
  `V90M_END_RETRAIN_FAILED` in a retrain. A normal Phase 2 takes 3 to 5 s;
  no recorded call comes near the limits.
- `v90m-replay` traces: the end code and the "retraining" lines change
  accordingly (renegotiations of V.34, x2 and K56flex no longer print
  retraining 1).

Changed (answering role, K56flex):
- A client that ignores our MP and sends x2's upstream (64 states,
  non-linear, expanded shaping) is decoded: its B1 fails under what our MP
  asked for (16 states, linear, minimum shaping), and the points kept
  since its E are decoded again under x2's configuration (3 every 2
  symbol periods, the live ones joining them; caught up after about
  110 ms); if B1 passes there, the data goes on under it (it ended with
  `V90M_END_K56_FAILED`). Its data mode costs about what x2's does on the
  CPU. A wrong B1 under both still ends the call, about 40 ms later than
  before. Calls whose B1 passes are unchanged.
  Simulation only.
- A client that gives up its renegotiation and retrains (its tone B during
  the renegotiation) is followed as a retrain from data mode is; the call
  ended at the renegotiation's time limit (`V90M_END_K56_FAILED`, 6 s).
  Simulation only.

Changed (calling role):
- V.90 and V.92: Sd-bar is waited for 2000 ms from the start of Ja, not
  1500 (a stated deviation from V.90 9.3.2.4 and V.92 9.5.2.2.1, which add
  no round trip: a digital modem may wait 500 ms after a whole Ja, so on a
  round trip of about 0.9 s or more one that follows the text cannot meet
  1500 ms; a live server answered about 2 s after Ja on a VoIP path). A
  call with no Sd now begins its retrain (or ends: `V90M_END_FAILED`, or
  `V90M_END_RETRAIN_FAILED` in a retrain; `V90A_ERR_SD` inside the
  calling modem) 500 ms later; nothing changes when Sd comes.
- V.90 and V.92: the DIL asks for Ucodes 0 to 100 only, the loudest at or
  under a third of full scale in either law (V.90 8.4.1 leaves the DIL's
  contents to the analogue modem); it asked for 0 to 119. A softphone's
  gain control was seen to hold louder codewords down and read what
  followed low for a third of a second (reported by an independent
  softmodem's live calls). The constellations never use an unmeasured
  level, so CP stays under a third of full scale too: most simulated lines
  keep their rate, some move a step either way. The DIL is 171 ms
  shorter (4 passes of 1818 symbols, not 2160) and Ja's descriptor 154
  bits shorter; start-up reaches data mode about 220 ms earlier. The
  robbed-bit verdict is taken at a quarter of the Ucodes measured from 64
  up (it was a fixed 16 of 64).
- V.34, V.90 and V.92: the far end's L2 is read for 280 ms, not 460 (V.34
  11.2.1.1.5, V.90 9.2.2.1.8: at most 500). Our tone now begins 290 ms
  after the far L2 began, which leaves the far end 300 ms or more before
  its own wait ends (600 ms plus a round trip, V.34 11.2.2.2.3; V.90's
  digital modem 650 ms, 9.2.1.2.5); at 460 ms it had about 100 ms. A real
  answering modem that used nearly all of those 100 ms ignored the
  reversal that followed (live calls reported by an independent
  softmodem). Phase 2 is 180 ms shorter; the probe analysis on 14 blocks of
  20 ms instead of 23 moves some INFO1c / INFO1a choices and so the rates
  of some simulated lines by a step either way. The answering side still
  reads 460 ms (docs/limits.md).
- A retrain's Phase 2 is bounded whatever the answerer does. An answerer
  that kept repeating its INFO0 (V.90 and V.92: INFO0d; V.34: INFO0a) sent
  the calling modem back to the start of the exchange each time, for as
  long as it went on, with `retraining` 1 and no `V90M_EV_ENDED`. Each
  repeat now counts as one of Phase 2's 4 restarts; past them Phase 2
  fails. Above that, a backstop ends the call when a retrain's Phase 2
  lasts 30 s: `V90M_END_RETRAIN_FAILED`. Only a call that has reached data
  mode is affected (before it, the 60 s start-up limit applies as before).
- V.34: too many retrains in a row once connected, a retrain's Phase 2
  that fails (the restarts above, or any of its own limits), the 30 s
  limit above, and a retrain that fails in Phases 3 and 4 (its training,
  or the carrier lost in it) end with `V90M_END_RETRAIN_FAILED`, as in
  V.90 and V.92 and on the answering side (they gave `V90M_END_LOST`).
- V.90 and V.92: a Tone B (the server's retrain) during a cleardown of
  ours no longer turns it into a retrain. After `v90m_cleardown` the
  cleardown goes on and ends with `V90M_END_CLEARDOWN_OURS`. The same holds
  for the cleardowns the modem makes by itself: when no downstream rate
  fits (a server retrain no longer rescues it), and when one retrain more
  is due past the limit (`V90M_END_RETRAIN_FAILED`, as before).
- V.90 and V.92: PCM is chosen only when the answerer's JM names a digital
  modem (V.8's PCM category, "V.90/V.92 digital"). A JM naming only "PCM
  analogue" (an analogue V.90/V.92 modem answering, which cannot carry a
  PCM downstream) selected V.90 and the call failed in Phase 2
  (`V90M_END_FAILED`); it now gives V.34 (or the lowest mode in
  common). Against this library's answerer, whose JM names the digital
  modem, nothing changes.
- V.92: a CPd that carries only some of its three parts (moduli, filters,
  constellations; Table 30's bits 19 to 21), as a digital modem may send
  in a rate renegotiation when only part of it changed, is merged with the
  CPd before it: the parts it leaves out are kept. It was refused, and the
  renegotiation became a retrain (8 to 11 s each; past the limit,
  `V90M_END_RETRAIN_FAILED`). The first CPd after Phase 3 (start-up or
  retrain) must still bring all three parts, else that start-up or
  retrain fails as before. This library's answerer always sends all
  three; no real server's partial CPd has been seen.

Changed (V.34, both roles):
- A cleardown of ours (`v90m_cleardown`) is no longer turned into a
  retrain: the far modem's retrain tone (Tone A to the caller, Tone B to
  the answerer) heard during it is ignored, and the renegotiation's
  time-out in it ends it as the cleardown it is. Either way the call ends
  with `V90M_END_CLEARDOWN_OURS` (it began a retrain, which ran on to
  whatever end the retrain found).

Changed (the upstream QAM receiver in data mode: V.34 both roles, V.90
answering, x2 and K56flex):
- A click on the line in data mode no longer leaves the upstream deaf for
  the rest of the call. A sample more than 18 dB above the input RMS
  measured at S (the AGC gain is set then and stays fixed in data mode) now
  enters the equaliser as silence; a full-scale click is only caught when
  the line was below about -12 dBm0 at S (see docs/limits.md). A full-scale
  click of 0.75 ms used to move every equaliser tap as it passed, and at
  the band edges the tracking never took that back: x2 decoded garbage for
  the rest of the call with no end code; V.90 and V.34 went into a rate
  renegotiation or a retrain. Now the bits around the click are lost and
  the upstream is clean again at once. Training is not affected (some of
  its peaks are that loud). In the recorded calls, the output changes only
  where the line's hang-up click arrives in data mode, in the last 72 ms of
  the recording.

Changed (V.22bis, both roles):
- The wait for the end of a far-end S1 is bounded at 1 s (S1 is 100 ms): a
  steady tone at the receive carrier (1200 or 1205 Hz for the answerer,
  2400 for the caller) looks like S1 for as long as it lasts and kept a
  connected call in that wait with no end code for as long as it went on
  (600 s in the test). In a retrain the wait now ends with our own retrain
  signal, so the retrain limit applies and the call ends `V90M_END_LOST`
  (about 11 s); in start-up it goes back to waiting for the far end.
- The V.22bis receiver forms its carrier-loop and equaliser products in 64
  bits (they overflowed a signed 32-bit value on a full-scale click into a
  high gain early in the data, an undefined behaviour); output is
  unchanged where they did not overflow.

Changed (V.92, both roles):
- The detector of Ru, Su and Sd (the answering V.92 modem's Phase 3, data
  mode and rate renegotiation; the calling side's wait for Sd) forms its
  correlations in 64 bits: with samples past about 23170 they overflowed a
  signed 32-bit value, an undefined behaviour. Output is unchanged where
  they did not overflow; a full-scale Ru (to 32767 and -32768) is detected.
- The CPd design (answering V.92) refuses, as an unusable channel, a
  channel estimate whose arithmetic leaves 32 bits; the call ends as for
  any failed design (`V92D_ERR_DESIGN`). On a long low-pass tail, which the
  caller's own training decides, its vectors overflowed a signed 32-bit
  value (and the residual ISI a 64-bit one), an undefined behaviour after
  which it ran on with wrapped values. A residual ISI 16 times the
  cursor's power or more now saturates its estimate instead of wrapping.
  Designs that stayed in range are unchanged.
- The CPd design's trials no longer read past the end of their channel
  buffer when the cursor sits so late (a channel peak in the last taps of
  the estimate) that the feedback taps after it reach the end; the read
  was an undefined behaviour. Other designs are unchanged.
- Answering V.92, data mode and rate renegotiation: a line that goes dead
  (the caller hangs up and the network sends the idle code) ends the call
  as a carrier loss (`V90M_END_LOST`) after the usual half second. The
  echo canceller then gives out its own estimate of our echo, as loud as
  the echo was: the carrier watch took that for the caller's signal and
  data was delivered from it, and when what we sent was periodic (our Rd)
  the Ru detector took it for the caller's Ru and started a rate
  renegotiation (or, in ours, went on to Phase 4) instead. Now the carrier
  watch wants the caller's power in the line as well as after the
  canceller, and no Ru is taken while the line has brought nothing but the
  idle code (within +-8) for 24 samples. The caller's Ru is detected as
  before, down to the same level.

Fixed:
- Answering role, V.90 and V.92: a caller that picks a quiet TRN1d (a
  small UINFO in INFO1a) and sends loud audio while it should be silent
  drove the echo canceller's taps past their 32-bit range (signed
  overflow), and a loud transmit through such taps then overflowed the
  adaptation step. The taps now stop at their largest value, and the
  step is held. A robustness fix
  against hostile audio, with no memory-safety impact: the hostile
  caller's own call is the one that suffers. Every other call is
  unchanged.
- Answering role, x2, K56flex, V.34, V.90 and V.92: the receiver of the
  V.34 upstream overflowed (signed overflow) on loud or abrupt audio after
  S, such as full-scale noise or runs of -32768, and its mse could go
  negative. Its arithmetic is now defined throughout and gives the same
  results as before, the taps are held within range, and the mse stays
  between 0 and its clamp (6 dB). A robustness fix against hostile audio,
  with no memory-safety impact; every call computes as it did, the
  recorded calls' hang-up clicks included.
- Answering role, V.92: an echo estimate past about 3.1 M (canceller
  taps at their limit, as the hostile caller above can make them) wrapped
  the design's noise term, so that the line read as quiet and the design
  picked too dense a constellation for the caller's upstream. The term now
  saturates. Only the hostile caller's own call was affected.
- Answering role, a V.21 caller without V.8 (three ISP calls,
  2026-11-23): it answers ANSam with its mark, a steady 980 Hz, sends no
  CM and waits for our 1650 Hz. We went on to V.22 and fell back to V.21
  only after 8 s of silence, which its mark never gave (V.22's carrier
  detect took it), and sent V.22 and the 2225 Hz Bell tone until the
  caller hung up. Now, with V.21 offered, 200 ms of 980 Hz in the V.22
  wait (heard as Bell 103's 1270 Hz is, behind the same band-pass) starts
  V.21 answering at once: connected about 0.35 s after the mark is heard.
  V.22, V.22bis, Bell 212A and Bell 103 callers, V.8 callers and a silent
  or noisy line are answered as before; no recorded call changes.
- Answering role, a caller behind a packet network (an ATA's or a VoIP
  gateway's jitter buffers): the echo of the far hybrid comes back about a
  round trip late, 300 ms on a Cisco IOS FXS port, past the 160 ms the echo
  delay search covered; the canceller sat on nothing, the upstream error
  stayed near -16 dB and the caller retrained. The search now ends a little
  past Phase 2's round trip, as V.90 does since Will Sowerbutts's
  `ecdly_near` (PR #1), in V.92 (PCM upstream), x2 and K56flex too
  (K56flex also starts it that much later, when the echo of TRN1A is back).
  A round trip under 128 ms changes nothing. V.34 needed nothing: its far
  canceller is placed on the round trip already. Tested with a far echo
  20 dB down at 300 ms and 400 ms, and at 100 ms, for V.90, V.92, x2,
  K56flex and V.34: the delay within 12 samples of the echo, the upstream
  error below -30 dB (V.92: its decoder's SNR above 30 dB), the data clean.
- V.92, answering role: our cleardown (`v90m_cleardown`) ends with
  `V90M_END_CLEARDOWN_OURS` within 3.5 s whatever the caller does. It
  waited for the caller's Ru-bar and a new CPd design: a caller that no
  longer heard us (or a design refused) turned the hang-up into a retrain
  8 s later and the call ended some 18 s after the request. Now no design
  is made (the CPd in use, with drn = 0) and nothing in the cleardown
  retrains; any end of it is ours.
- V.92, answering role: our cleardown sends what V.92 9.11 asks, a rate
  renegotiation (9.8.1.1) that carries drn = 0: Rd, Rd-bar, TRN2d, then
  SUVd until the caller's SUVu, then a single CPd with drn = 0 followed by
  SUVd, with the acknowledge bit once the caller's CPu is in (9.8.1.1.2,
  9.6.1.1.2). It is over once the caller has acknowledged the CPd and has
  our SUVd' (where 9.6.1.1.4 would send Ed): some 0.3 s with the simulated
  caller. Before, four CPds went out back to back right after TRN2d, with
  no SUVd and no wait for the caller's SUVu; only this library's own
  caller and the simulator took that. A caller that never acknowledges
  is given 3.5 s.
- V.92, calling role: the digital modem's cleardown (a CPd with drn = 0)
  is acknowledged before we go silent, as V.92 9.6.2.1.2 asks: what we
  send after it (SUVu, or CPu if it was not yet out) carries the
  acknowledge bit, and the call ends with `V90M_END_CLEARDOWN_FAR` at
  9.6.2.1.4's point (our acknowledging sequence out, the digital modem's
  SUVd' / CPd' or Ed in), one sequence later, or 100 ms + a round trip
  after the CPd when no acknowledge comes (9.6.2.1.3's wait). No E2u: it
  leads to B1u and data, which drn = 0 rules out. We hung up on the CPd at
  once, so this library's answerer, which waits for the acknowledge,
  ended only at its 3.5 s limit; now about 0.4 s after its request.
- V.92, answering role: a CPd the caller does not answer (9.6.1.1.3) is
  repeated one copy at a time, with SUVd between the copies: 9.6.1.1.2's
  single CPd followed by SUVd, once per copy (V.92's Figures 12 to 14 draw
  no repeat). The repeats went out back to back until the answer came;
  a real Agere engine is reported to clear down on that. A caller that
  answers the first CPd (every real call recorded) sees no change.
- V.92, answering role: the rate drop the answering modem starts itself
  when the upstream decoder reports bad frames asks for one step (4000
  bit/s) below the rate in use. Every earlier drop was counted again: in a
  call that began at 40000 the second drop asked for 28000 instead of
  32000, and from 48000 the call lost PCM upstream at the fourth drop
  rather than (at the latest) the seventh. The drops also held every later
  renegotiation down, the caller's included (one whose ceiling fell below
  24000 bit/s ended in a retrain without PCM upstream); they no longer do.
- V.92, answering role: a caller whose data mode arrives louder or weaker
  than the CPd design asked for (implementations differ on the power
  reference of V.92 8.8.3) is decoded. B1u failed (`V92D_ERR_B1`, then a
  retrain with PCM upstream off) when the caller was off by 10 % or more
  either way. The answering modem now measures the caller's gain on the
  first 144 symbols of B1u (their power against the design's trial of the
  encoder, then the scale at which the symbols sit on the points) and, if
  it is off, decodes B1u again from its start with the samples scaled.
  Simulated, 0.4 to 3.0 of the design are measured within 1 %; data flows
  without error from 0.4 to 1.5 on every line tried, and above that on a
  short line (docs/limits.md for the limits). A scale is taken only within
  3/4 to 4/3 of what the power says, and only where at least 3/4 of the
  symbols sit on the points and clearly more than at the designed level;
  where none is taken (every recorded call) the call is decoded exactly as
  before. The measurement costs one tick of some 175 k ARM instructions in
  any call whose B1u does not sit well on the points at the designed level
  (21 of the 26 recorded calls that reach B1u), 14 k in the others.
- V.90 and V.92, calling role: the last data frame before every Rd of
  the digital modem's (its rate renegotiation or cleardown, or its answer
  to a renegotiation or cleardown of ours) is delivered. It was dropped,
  21 to 42 bits at each such Rd: V.42 sent it again, without error control
  it was lost.
- V.90, answering role: the upstream data the caller sent before its S (a
  rate renegotiation or cleardown, the caller's, or its answer to ours) is
  delivered but for one mapping frame. The decoder's decision delay still
  held some 13 ms of it (24 4D symbols, up to 5 mapping frames) when S was
  heard, and it was dropped; V.42 sent it again, without error control it
  was lost. Now the whole mapping frames that end at least one frame before
  where S was found to begin go on (S's start is found from its two points
  among the last symbols; a channel turns the first few, so the start can
  be found late, and the frame of margin keeps a frame that S cut, or that
  holds S, from being delivered). Calls without S in data mode are
  unchanged.
- V.92, answering role: the same for the caller's Ru. The data frames the
  decoder held that end at least one data frame before where Ru was found
  to begin (Ru repeats every 6 samples) are delivered; they were dropped
  (some 13 ms). What the caller's prefilter held when Ru began (about
  `dly` / 12 data frames, 10 at 32000 bit/s) never reaches the line and is
  still lost without error control (V.92 begins Ru on a data frame
  boundary): docs/limits.md.
- V.90, calling role: S (a renegotiation or cleardown) begins once the
  mapping frame under way is sent, up to 7 symbols later. It began at
  once, and the rest of the frame, its bits already taken from the host,
  was not sent.
- V.34, both roles; x2 and K56flex, answering (their V.34 upstream): the
  data the far end sent before its S in data mode (a rate renegotiation or
  cleardown, either end's, or x2's rate change) is delivered but for one
  mapping frame, as V.90's above. The decoder's decision delay held up to
  5 mapping frames when S was heard, and they were dropped. An S heard
  before the decoder holds four symbols of it (its carrier line can build
  up early; the newest two decoder inputs already look like S's points) is
  waited for, up to 32 samples, so that its start can be found; this
  applies to V.90 answering too. One that is not found still drops them,
  as before, and what is heard as S on noise is taken at once, as before.
- V.34, both roles: our S (a rate renegotiation or cleardown, ours or our
  answer to the far end's) begins once the mapping frame under way is
  sent, up to 7 symbols later. It began at once, and the rest of the
  frame, its bits already taken from the host, was not sent. Together:
  exactly one mapping frame is lost each way across a renegotiation
  between two of ours, where 5 or 6 were (390 to 468 bits at 31200 bit/s).
  Calls without S in data mode are unchanged.
- x2 and K56flex, answering: the client's S is watched for from its B1's
  first symbol on. It was watched for only once data moved both ways, so
  an S that came while its B1 was being decided or our own data had not
  begun (K56flex: up to some 67 ms after its E; x2: until our start
  segment was out, some 510 ms) was decoded as data until it was heard:
  up to 5 mapping frames of bits that were not data (390 at 31200 bit/s)
  were delivered, or (x2) the rate change was never seen and the rest of
  the call was garbage. Now such an S is followed as any renegotiation:
  the frames before it go on but for the margin frame once B1 has passed,
  nothing before it is data if B1 has not been decided. x2: data moves
  again only once our answer's start segment is out (`x2tx` no longer
  reports data next at the end of a start segment with the client's rate
  change pending), and none of the host's bits go down before it. K56flex: our R2
  then waits for our first data frame (with our MP, MP' or E still going
  out it began at once, which the client does not look for). An S within
  about 40 ms (60 ms for a client that ignores our MP) of its data ended
  the call (`V90M_END_K56_FAILED`); it is now followed too.
- K56flex, answering, a client that ignores our MP: its S while the stored
  points are being caught up with (about 110 ms after its B1 failed under
  what we asked) lost 6 to 18 mapping frames (the decoder was behind the
  line: S was not found in it, and the points still stored were dropped).
  Now the stored points go on into the decoder at the same pace during its
  S and S-bar, up to where S begins: the margin frame is lost, as
  otherwise. Calls without S near the start of data are unchanged.
- V.92, calling role: the clock offset measured on the digital modem's L2
  can no longer overflow (undefined behaviour in C) when the line turns
  its tones far beyond 1000 ppm per block; it gives the +-1000 ppm limit,
  as it did whenever the computation did not overflow. Every other result
  is unchanged.
- m68k: built with GCC 12.3 for m68k (and maybe other versions) at -O1 and
  up, the V.34 receiver's carrier (`qamrx_init`) and the answering V.90
  receiver's clock (`v90arx_clock`) were computed from the wrong stack
  slot (a compiler wrong-code bug), so V.34 did not train and the V.90
  clock was garbage (a value that depends on the binary's link layout).
  Both are now written in a form that compiler gets right; the result on
  every other target is the same as before. The port matrix builds m68k
  with `-fno-omit-frame-pointer`, with which the suite passes under GCC 12.3.
- Long calls, both roles, every modulation: the modems' sample clocks and
  counters no longer overflow (undefined behaviour in C) after 2^31 samples
  or symbols. The V.34 receiver (the upstream of V.34, V.90 answering, x2
  and K56flex) stopped after 58 to 62 hours of data mode, the V.90 calling
  receiver and the V.92 answerer's upstream decoder after 74.6 hours, each
  with the call left in data mode and no data moving. The clocks now wrap
  or stop at their limit as defined C, and the receivers' sample and
  symbol numbers are brought back every 2^30 in data mode; the V.34
  receiver's symbol count goes on from 0 past 2^31 - 1, so that its
  timing nudge every 1024 symbols keeps running (held at the limit it
  would have stopped after 174 hours at 3429 baud). A host that
  keeps calling `v90m_process_*` after `V90M_EV_ENDED` no longer overflows
  them either. Shorter calls are unchanged.

Changed (API: callbacks, NULL, configuration checks):
- From a callback (`getbit`, `putbit`, `on_event`), `v90m_reset` on the
  modem that calls it returns `V90M_ESTATE` and changes nothing (it reset
  the modem under the block being processed: undefined behaviour), and
  `v90m_destroy` takes effect at the end of the sample under way: no event
  after it, the rest of the block is silence (linear 0, mu-law 0xFF, A-law
  0xD5), the modem is freed when owned, and `v90m_process_*` returns
  `V90M_OK` (it freed the modem under the block: a use after free).
  `v90m_init` on the modem's own memory from a callback is documented as
  not allowed.
- NULL: every function checks its object (and the struct that
  `v90m_get_state`, `v90m_get_stats`, `v90m_ec_get_status` fill): an `int`
  function returns `V90M_EINVAL` (`v90m_ec_state`, `v90m_ec_tx_idle`,
  `v90m_ec_tx_busy`, `v90m_ec_get_break` included), a `size_t` or
  `unsigned long` one 0, a `void` one does nothing; `v90m_retrain`,
  `v90m_cleardown`, `v90m_ec_reset` and most `v90m_ec_*` and
  `v90m_async_*` functions crashed. The four per-bit functions
  (`v90m_ec_tx_bit`, `v90m_ec_rx_bit`, `v90m_async_getbit`,
  `v90m_async_putbit`) are not checked: their object must not be NULL.
- `tx_level` above `V90M_TX_LEVEL_MAX` (16384, new) is `V90M_EINVAL`: a
  larger one overflowed (`INT_MAX`: undefined behaviour) or wrapped the
  16-bit tone amplitude (from 23171 up: a sign-flipped, clipped answer
  tone).
- Answering with x2 or K56flex, `max_up_bps` 1..2399 is `V90M_EINVAL`: it
  left the client no upstream rate after the point of no return, and the
  call ended `V90M_END_X2_FAILED` / `V90M_END_K56_FAILED`.
- Answering, `V90M_MOD_BELL212A` without `V90M_MOD_V22` is `V90M_ENOTSUP`
  (it was accepted and Bell 212A never offered).
- `v90m_ec_create`, `v90m_ec_init`, `v90m_ec_reset` check the
  configuration: a value outside the ranges now written next to each field
  of `v90m_ec_cfg` is `V90M_EINVAL` (it was clamped or taken as something
  else: `comp_policy` 3 as AUTO, `establish_ms` < 0 as never, `t403_ms` < 0
  as off, `v42bis_p1` above 2048 agreed but not run, and so on).
- `v90m_ec_send_break` with an `opt` other than the three `V90M_BRK_*` is
  `V90M_EINVAL` (0x80 went out as a combination V.42 does not define).
- `v90m_ec_tick` with `ms` above `INT_MAX` expires the timers (it extended
  them).
- Memory: `V90M_MEM_SIZE` is 108 KiB (it was 120 KiB), and
  `v90m_mem_size()` 106320 octets on x86-64 (118824), 106016 on ARMv5
  (118512): the calling side's modulations after V.8 share memory, which
  leaves the answering side's state the larger. Rebuild against the new
  header.

Fixed (V.42/MNP and the API):
- XID values longer than they need to be: a value padded with leading
  zero octets past 4 (V.44's past 3) was read from its leading octets
  (N401 sent as `00 00 00 08 00` read as 1 bit, V.44 P1T 2048 in 4
  octets as 8, and the call released for a negotiation failure). The
  padding is now read through; a longer value that is not zero there is
  out of range, as one too large is. A 4-octet k or V.42 bis value of
  2^31 or more was taken as absent (the default); it is now out of range
  too: for k and P1 our own value is used, and a V.42 bis P2 that large
  is refused as a negotiation failure, as any P2 above 250 already is.
  Calls whose XID values fit are
  unchanged.
- `v90m_ec_abort` stops the endpoint in every state, and
  `v90m_ec_state` says `V90M_EC_DISCONNECTED` (reason `V90M_EC_R_LOCAL`)
  on return. In the detection phase it did nothing (the endpoint went on
  to start-stop mode at T400 and delivered what the line carried); in
  start-stop mode it did nothing (data kept moving, writes were taken);
  in error-corrected mode the state showed it only after the next call.
- An originator with the detection phase takes the answerer's HDLC flags
  as the sign of an error-correcting answerer, as the answerer takes the
  originator's: against an answerer without the detection phase (V.42
  7.2.1) it went to start-stop mode at T400 and read the flags as
  characters, while the answerer waited for a SABME.
- Documented: after a `v90m_destroy` from `getbit` or `putbit`, the rest of
  that sample still calls `getbit` and `putbit` with the host's `user`
  pointer; free the user object only after `v90m_process_*` returns.

Changed (error control, V.42 / LAPM):
- Our XID command gives the HDLC optional functions in three octets (bit 16
  set; it gave four): the form real modems send, and some (an Agere
  SV92PP) drop everything after a mask of another length, our V.42bis and
  V.44 offer with it. Answers still have the form of the command.
- A responder that answers a smaller `k` or `N401` than we proposed for our
  sending direction is taken at its word (it was raised to our value or
  the default, more frames than it said it could take).
- Bounded waits (a ruling that departs from V.42, which starts the count
  again at each recovery): after `n400` recoveries (timer recoveries, and
  go-backs on a REJ that acknowledges nothing) with I frames
  unacknowledged and none acknowledged in between, the next one releases
  the link with `V90M_EC_R_N400`. A peer answering every poll, or every I
  frame with such a REJ, but never acknowledging kept the link up for
  ever. A busy peer (RNR) is not counted; a destructive break does not
  start the count again.
- V.42bis P1 is proposed at most at `V42COMP_MAX_CODEWORDS` (2048), and a
  compression direction agreed but not runnable releases the link with
  `V90M_EC_R_COMPRESSION`. (Through the API, `v42bis_p1` above 2048 is
  already `V90M_EINVAL`; the endpoint underneath agreed 4096 and then ran
  uncompressed while the far end compressed.)
- The HDLC receiver's count of consecutive flags saturates (at 65535): on
  an idle link with T403 off it overflowed after about 85 hours (signed
  overflow).
- `v90m_ec_mem_size()` unchanged (49792 on x86-64).

Changed (build and install):
- The shared library's SONAME is `libv90modem.so.MAJOR.MINOR` while MAJOR
  is 0: `libv90modem.so.0.6` for this release (it was `.so.0` for every
  0.x, so a program built against 0.4 loaded 0.5 and passed it structs of
  the old layout), `.so.MAJOR` from 1.0. The links installed are
  `libv90modem.so` and `libv90modem.so.0.6`. Programs linked against the
  shared library must be linked again.
- The static library no longer defines `v90m__answer`, `v90m__orig` and
  `v90m__ec` (internal accessors that looked like API): renamed
  `v90m__i_*` like every other internal. `make check-symbols` rejects
  them; `make check-soname` (part of `make check`) checks the SONAME.
- Internal, not API: a host whose tests reach into the library's
  internals must change them. In the static library `v90m__answer()` is
  now `v90m__i_answer()` (the sources, `api/v90modem_priv.h`, keep the
  short name), and what it points at changed: `answer_t`
  (`modem/answer.h`) is reorganised (its schemes moved to
  `modem/ans_*.c`; `answer_tick` and the phase names stay, the fields
  behind them may not), and the calling side's
  `orig_t` keeps its engines in one union (`o->e.v90`, `o->e.v34`,
  `o->e.leg`). Nothing in `include/v90modem.h` is affected; internals may
  change again in any version.
- `make uninstall` also removes a `libv90modem.so.0` link left by 0.5.0 or
  earlier once it points at nothing. Packagers: the `.so.0` link is no
  longer installed.
- `make check-version` also checks README's "This is X" and the `.so`
  names in docs/getting-started.md; `make check-headers` covers `api/`.
- `make verify` (per commit: the golden outputs of every test program,
  the replay proof of the recorded calls, the bench hashes, UBSan, the
  armv7hf and big-endian short suites, the fixed-point check) and `make
  verify-phase` (the release proof: armv5, the port matrix, the benches
  under qemu, the costs); `make cost-v42`, `make cost-x2-v42`.
  docs/testing.md.

Fixed (start-stop characters, V.14):
- The queues of `v90m_async_*` hold 512 octets each way, as documented;
  they held 511 (Will Sowerbutts). A character received with the receive
  queue full is still dropped without a count (documented).

Faster (output identical, bit for bit; ARMv5 instructions counted under
qemu, M a second of line in data mode, 0.5.0 -> 0.6.0):
- x2 answering: 82.57 -> 56.58 (32000); with our V.42 endpoint on its
  data (`make cost-x2-v42`, new), 32000 / 56000: no compression 58.89 /
  61.50, V.42bis 69.24 / 77.19, V.44 89.25 / 108.78. Still one x2 call
  per box: two with V.42bis would need 2 x 77.19 = 154.37 M of about
  122 M.
- V.90 answering 39.20 -> 31.19; V.34 answering 40.53 -> 33.42; K56flex
  answering 39.27 -> 32.12, a client that ignores our MP 84.43 -> 58.60.
- V.90 calling 55.11 / 59.31 -> 46.97 / 50.95 (0 / 100 ppm); V.92
  calling 69.95 / 74.32 -> 62.12 / 66.52. Bell 103 / 212A 9.88 / 4.66
  (9.86 / 4.43: 212A's rise is the 64-bit products of the V.22bis fix).
- V.42, per endpoint at 56 kbit/s both ways (before -> after the V.42
  work): no compression 7.96 -> 5.21, V.42bis 11.81 -> 9.08, V.44 12.19
  -> 9.48.
- How: the V.34 non-linear decoder without most 64-bit divisions, the
  Viterbi add-compare-select and the subset slicer in one pass, divisions
  by powers of two as shifts, the interpolators in straight runs, each LMS
  step forming the next dot product, V.42's per-bit path inline with the
  FCS by table, and smaller exact forms (`docs/history/audit-0.6.md`,
  Tasks 30 to 36). Each was checked against the code it replaced, by
  exhaustive or wide random tests where the arithmetic changed, and by the
  unchanged outputs above.
- A compiler builtin is used only behind a C99 fallback with the same
  result (`modem/compiler.h`); `-DV90M_NO_BUILTINS` takes the fallbacks.

Refactored (no change in behaviour): the answering modem is one file per
scheme behind a phase table (`modem/ans_*.c`); the V.34 upstream receiver
is one (`modem/v34up`) for V.90, V.34, x2 and K56flex; the V.90 / V.92
analogue modem is split by job (`modem/v90a_*.c`); V.42's configuration
and status lists are generated from one table
(`api/v90modem_fields.h`); V.42bis and V.44 behind one interface.
DESIGN.md, section 2.

Documentation: docs/api.md, the header and docs/answering.md agree on
`rtd` and `echo_delay` (x2 and K56flex included; calling, `echo_delay`
-1 is taken as 0 and more than 511 as 511); docs/calling.md: run V.42 when
calling (our CM always names LAPM), and the end codes of a far-end
hang-up; docs/answering.md: a caller that never sends CJ is served after
5 s of JM; DESIGN.md: the implementation-defined behaviours assumed
(arithmetic right shift of a negative value, wrapping conversion to a
signed type); docs/limits.md: "Bounds and clocks", the 0.6.0 costs.

## 0.5.0 (2026-11-21)

K56flex, Rockwell's and Lucent's 56k scheme of 1997, on the answering
side, as its server: experimental, and off unless asked for. With it off,
the answering modem's octets are 0.4.0's on all 106 recorded calls (the
replay byte-identical with V.92 and x2 each on and off), and 0.4.0's tests
pass. The x2 and V.42 fixes below change behaviour where they apply: an
x2 client's Tone A now ends the call; V.42's receiver takes a frame whose
opening flag was lost after a run of ones, on every call with error
control; V.42's transmitted bits change only for a program that calls the
new `v90m_ec_line_stopped`.

What has been shown: K56flex (answering, experimental, off by default)
connects to Motorola's SM56 soft modem run under emulation, V.42 data both
ways at 32000 to 52000 bit/s down and 31200 up, with no pad and with
robbed bits; its decoder takes our data at every rate, pad and robbed-bit
pattern; not yet tried on a Rockwell or Lucent modem.

Added (answering role):
- K56flex (`V90M_MOD_K56`, with `V90M_MOD_V34`, not in the defaults),
  offered on a mu-law line in V.8bis before V.8: at least 400 ms of
  silence after answering, then CRe; a caller that answers with CRd gets
  our CL with the K56flex block (the CL a real K56flex server sent in a
  recorded call), and one whose MS carries the block gets ACK(1): K56flex
  is agreed, and x2 (if offered too) is not offered in that call. V.8
  follows in every case and decides as without K56flex: a caller whose CM
  offers PCM while V.90 is offered gets V.90.
- An agreed client that asks for K56flex in its INFO1c, with the upstream
  at 3200 symbols a second, gets INFO1a flagged for K56flex (the point of
  no return), then K56flex's training and data: PCM downstream at the
  rate the client asks for, 32000 to 56000 bit/s in steps of 2000 (capped
  by `max_down_bps`), behind no pad, 3 dB or 6 dB, with robbed bits as the
  client reports them; V.34 upstream as our MP asks it (16 states, linear,
  minimum shaping), up to 33600 (capped by `max_up_bps`). Any other agreed
  call is V.34, as without K56flex.
- The client's rate renegotiations and retrains are followed; we start
  neither.
- The ring lists and constellations of every rate and pad are included
  data (`modem/k56tab.c`, about 1.9 KB, generated by
  `tools/gen_k56_tables.py` from the values D-Modem published from
  Motorola's SM56 driver; no rule we tried reproduces them).
  `docs/limits.md`, "Included tables (K56flex)".
- Tools: `v90m-replay -k` (K56flex offered), `make crd-scan RECS=<dir>`
  (the CRd detector over recordings), `make test-k56-sm56 DMODEM=<dir>`
  (Motorola's SM56 under D-Modem's harness, kept outside the repository,
  as the caller), `make bench-k56`, `make cost-k56`, `make k56-dump`.

API changes:
- `V90M_MOD_K56` (0x0200): answering only (calling: `V90M_ENOTSUP`), and
  only with `V90M_MOD_V34` (without: `V90M_ENOTSUP`). Not offered with
  `alaw`.
- `V90M_CONN_K56FLEX` (appended to `v90m_conn`): `tx_bps` is the
  downstream payload rate, 32000 to 56000 (a Rockwell modem prints the
  same figure), `rx_bps` the client's V.34 upstream.
- `V90M_END_K56_FAILED` (appended to `v90m_end`): the client took up
  K56flex (our INFO1a flagged) and its start-up, a rate renegotiation or
  a retrain of the client's did not complete, or it retrained a third
  time in a row. There is no way back to V.34 after our flagged INFO1a.
- In K56flex `v90m_retrain` gives `V90M_ESTATE`; `v90m_cleardown` ends the
  call at once, with nothing sent (`V90M_END_CLEARDOWN_OURS`). The client's
  renegotiation gives `V90M_EV_DATA_STOPPED`, `V90M_EV_RATES`,
  `V90M_EV_DATA_MOVING`; one asking for rate 0 ends the call as
  `V90M_END_CLEARDOWN_FAR`. The client's retrain gives
  `V90M_EV_DATA_STOPPED` with `retraining` set, then `V90M_EV_DATA_MOVING`;
  `v90m_stats.retrains` counts it. Only its tone B in data mode is
  followed: a client that retrains again during a training ends the call
  at that training's time limit (`V90M_END_K56_FAILED`).
- With `V90M_MOD_K56` set every caller hears our answer tone later than
  without it: 1.790 s for a caller without V.8bis, 3.807 s for a V.8bis
  caller without K56flex, 3.413 s for a K56flex client (measured in the
  simulator).
- `V90M_MEM_SIZE` and `v90m_mem_size()` are unchanged (118824 on x86-64,
  118512 on 32-bit ARM).

Added (error control):
- `v90m_ec_line_stopped`, for `V90M_EV_DATA_STOPPED` (the falling edge of
  `v90m_state.moving`), called within the sample it happens, as
  `v90m_ec_line_restored` now is on the rising edge. After it,
  `v90m_ec_line_restored` aborts the frame the stop cut if it is still
  going and opens the next frame with two whole flags; without it,
  `v90m_ec_line_restored` only polls, as before. Optional.
  `v90m_ec_mem_size()` is 32 octets more (49792 on x86-64);
  `V90M_EC_MEM_SIZE` is unchanged.

Fixed (found on a live x2 call: a U.S. Robotics 56K FAX EXT, flash 5.1.4,
x2 at 56000 / 28800 with PPP, 24 of 255 blocks resent; confirmed on a
second live call with the fixes: 3 min 50 s, two rate changes up, 4 of
293 resent, link NAKs 12 -> 2, pings 90 of 90, worst 590 ms against
2.9 s):
- V.42 receiver: a frame whose opening flag was lost after a run of ones
  (seven or more) is taken when its FCS holds. A U.S. Robotics x2 client
  resumes that way after its rate change; the frame was dropped, and five
  frames were resent each time after the client's poll, some 2.6 s later.
- x2: the client's Tone A in data mode or its rate change (a retrain it
  asks for, which x2 cannot serve) ends the call with
  `V90M_END_RETRAIN_FAILED`, within some 70 ms in the replay of the first
  call, instead of the watchdog's `V90M_END_LOST` many seconds later. The
  confirming call had no retrain, so this is tested by replay only.
- `v90m-replay` decodes x2 data mode both ways, its echo canceller fed the
  recorded transmit (built with the trace hooks only; the library is
  unchanged by it), and prints each change of the modem's `connected`,
  `moving` and `retraining`.

Limits (`docs/limits.md`, "K56flex (answering)"): offered only behind
`V90M_MOD_K56`; no A-law K56flex; we never renegotiate or retrain
ourselves, so a degrading upstream ends the call at the watchdog
(`V90M_END_LOST`); the tables of Lucent clients are assumed to be the
same and are unverified. K56flex data mode costs about what V.90's does
(39.0 M ARM instructions a second at 56000 against V.90 answering's 38.9 M,
`make cost-k56`): it asks the client for V.90's upstream options.

## 0.4.0 (2026-11-20)

x2, U.S. Robotics' 56k scheme of 1997, on the answering side, as its
server. Off unless asked for. With it off, the answering role is as in
0.3.0; the calling role's V.8 receiver now also accepts a JM whose carrier
is inverted after each repeat (see "Changed (calling role)").

What has been shown: at 32000 bit/s (rate index 1, the start-up rate) x2 is
decoded by the emulated U.S. Robotics Courier, V.42 data acknowledged.
Above 32000 it is octet-identical to the U.S. Robotics I-modem and D-Modem's
server; the published courier-emu decodes no server above index 1; not yet
confirmed on a real modem. A real call from a U.S. Robotics modem decides
the rates above 32000.

Added (answering role):
- x2 (`V90M_MOD_X2`, with `V90M_MOD_V34`, not in the defaults): offered to
  a caller whose V.8 CM offers V.34 and no PCM, on a mu-law line. A U.S.
  Robotics x2 client that takes it up (its marker after our L1) gets x2:
  PCM downstream at the rate it asks for, 32000 to 56000 bit/s (all 15
  rate indices), behind no pad, 3 dB or 6 dB, and its V.34 upstream (up to
  28800). The client's rate changes in data mode are followed. Any other
  caller with x2 offered still gets V.34, but sees an x2 server's JM (the
  carrier inverted after each JM) and INFO0a (max_sr_diff 4, cme 1), as from
  a U.S. Robotics server. Tried in simulation and on recordings; not yet on
  a live call from a non-x2 V.34 modem. A caller whose V.8 receiver cannot
  take the inverted JM would fail V.8 (this library's 0.3.0 calling side
  did).
- The level banks of every rate and pad are included data
  (`modem/x2bank.c`, about 4.5 KB, generated by `tools/gen_x2_banks.py`
  from the values D-Modem published from the Quad x2 firmware; no rule we
  tried reproduces them). `docs/limits.md`, "Included tables (x2)".

API changes:
- `V90M_MOD_X2` (0x0100): answering only (calling: `V90M_ENOTSUP`), and
  only with `V90M_MOD_V34` (without: `V90M_ENOTSUP`).
- `V90M_CONN_X2` (appended to `v90m_conn`): `tx_bps` is the downstream
  payload rate, `rx_bps` the client's V.34 upstream.
- `V90M_END_X2_FAILED` (appended to `v90m_end`): the client took up x2 and
  its start-up, or one of its rate changes, did not complete. There is no
  way back to V.34 after the client's marker.
- `v90m_retrain` gives `V90M_ESTATE` in x2; `v90m_cleardown` ends an x2
  call at once.
- `V90M_MEM_SIZE` is unchanged (120 KiB); `v90m_mem_size()` is 8 octets
  more (118824 on x86-64, 118512 on ARMv5).

Limits (`docs/limits.md`): no A-law x2 (not offered with `alaw`), robbed-bit
lines not handled, no x2 calling side; the free sign of data frames differs
from the I-modem's (believed not checked by the client, unproven above
index 1); behind 3 dB the octets `dc` / `ed` are sent for the levels `e2` /
`f1`, as the Quad and the I-modem send them. x2 data mode costs about twice
V.90's CPU (82 to 84 M ARM instructions a second against 38.9 M): one x2
call per ARM926 box. K56flex is still not supported.

Changed (calling role):
- The V.8 receiver no longer reads the 180-degree phase flip between an
  x2 server's JMs as a character (an FF octet is taken as mark; no V.8
  octet is FF), which lost every JM after the first. Covered by the
  existing calling tests; not tried against an x2-offering answerer.

## 0.3.0 (2026-11-19)

The calling side gains V.92 and Bell, retrains and rate renegotiation in
V.90 / V.92, and fixes from comparing it with real callers' recordings.
Still simulation and own answerer only, all of it.

Added (calling role):
- V.92 as the analogue modem (`V90M_MOD_V92` with `V90M_MOD_V90`): PCM
  upstream when the answerer offers it in Phase 2, V.90 otherwise; rate
  renegotiation begun by the answerer; cleardown either way.
- Bell 103 and Bell 212A (`V90M_MOD_BELL103`, `V90M_MOD_BELL212A`, not in
  the defaults): on the 2225 Hz Bell answer tone, or on a carrier in the
  Bell answer channel when only Bell is offered; Bell 212A falls back to
  Bell 103 when no 1200 bit/s answer comes. The 212A handshake follows
  V.22; it was not checked against a Bell 212A specification. V.8 never
  falls back to Bell.
- V.90 and V.92: retrains begun by either end (`v90m_retrain`, or the
  answerer's Tone B) and rate renegotiation begun by either end; the
  modem begins one of its own when its receiver's error moves far from
  what the rate was chosen for, and a retrain when the line's level moved
  or the receiver is lost. Three retrains without a minute of data mode
  between them end the call.

API changes:
- `V90M_ROLE_ORIGINATE` accepts `V90M_MOD_V92` (only with
  `V90M_MOD_V90`: `V90M_ENOTSUP` without it), `V90M_MOD_BELL103` and
  `V90M_MOD_BELL212A`; nothing is refused with `V90M_ENOTSUP` any more but
  V.92 without V.90.
- `V90M_END_RETRAIN_FAILED` (appended to `v90m_end`): a calling V.90 /
  V.92 retrain failed, or one more was due past the limit.
- `v90m_retrain`: in the calling role also V.90 and V.92.
- `v90m_reset(m, NULL)` returns `V90M_EINVAL` (it crashed before).
- **Changed:** `v90m_ec_send_break` returns `V90M_OK` or `V90M_ESTATE`
  (it returned 0 or -1, and -1 is `V90M_EINVAL`). A caller testing for
  0 is unaffected; one testing for -1 must test for `V90M_ESTATE`.
- **Changed:** the answering role now refuses what the calling role
  refused: no modulations at all (`V90M_EINVAL`), and `V90M_MOD_V92`
  without `V90M_MOD_V90` (`V90M_ENOTSUP`). Before, it accepted both.
- `V90M_MEM_SIZE` 112 KiB -> 120 KiB (the calling side's receiver).
- The static library's internal symbols are renamed `v90m__i_*` instead
  of made local (some targets' relocations need them global); a program
  must not define names that begin `v90m__i_`. Still only the `v90m_*`
  functions are meant for use.
- The header's comments now say, per field and function, which role it
  applies to and every error return.

Fixed (calling role):
- The CM now carries the PSTN access category whenever it carries the PCM
  one, as every real V.90 / V.92 caller's CM does (V.8 6.3).
- The first JM after ANSam was lost (its receiver read part of the answer
  tone as a character); it is read now (V.8 8.1.2).
- V.90: data mode collapsed in some calls (the DIL's order, the band edge's
  image in the equaliser design, a stale channel estimate after a hold);
  the DIL's levels were snapped with the wrong gain behind a pad; the V.92
  timing loop moved during the DIL.
- V.32bis: S was taken on the end of the answerer's AC, and our TRN was
  too short for the answerer to choose the rate by.
- The calling side's heavy computations (the equaliser design, the DIL
  analysis, the CPt / CP designs) are spread over many samples: the
  heaviest single sample on ARMv5 went from 9.3 M to under 100 k
  instructions, V.92 data mode from 114 M to 74 M a second.

Fixed (answering role):
- V.92: bursts of upstream errors at 34666 to 37333 bit/s with a G.711
  codec on the receive path (the receiver's baseline follower).
- V.92: PCM upstream was dropped for the rest of the call after a retrain
  the answering modem began by itself.
- Phase 2's start and the end of probing cost half what they did on ARM
  (the same output).

Build and tests:
- `examples/call_loop.c`: a calling modem and an answering modem back to
  back through the public API; built by `make`, run by `make check`.
- `make check-ubsan`; `make check-arm` runs its programs in parallel;
  `tools/check-ports.sh`, the port matrix (16 targets, gcc and clang,
  little- and big-endian, 32- and 64-bit, win32): every target but m68k
  (an emulator fault) prints what the host prints.
- `CHANGELOG.md`.

## 0.2.0 (2026-11-17)

The calling role, from the moment the far end has answered (dialling and
call progress stay the program's). Simulation and own answerer only, all
of it. Bell on the answering side.

Added (calling role):
- V.8: CI (optional), CM / JM / CJ; an answer tone detector that tells
  ANSam from ANS.
- V.21, V.22 and V.22bis, after V.8 or after a pre-V.8 answer tone; V.22bis
  retrain.
- V.32bis and V.32: start-up (also Annex A after a pre-V.8 answer tone),
  retrain, the rate renegotiation the answerer asks for.
- V.34: Phase 2 with our own INFO1c decision, retrain, rate renegotiation,
  cleardown.
- V.90 as the analogue modem: the PCM downstream receiver, the DIL
  measured (pads, robbed bits, the law), CP designed, data both ways; the
  answerer's rate renegotiation followed; cleardown either way. No retrain
  yet.

Added (answering role):
- Bell 103 (`V90M_MOD_BELL103`, not in the defaults): a caller without
  V.8 that sends 1270 Hz gets 300 bit/s FSK. Tried with a real modem.
- Bell 212A (`V90M_MOD_BELL212A` with `V90M_MOD_V22`, not in the
  defaults): 2225 Hz after 4 s of an unanswered V.22bis answer sequence; a
  caller that then starts as V.22 does is a Bell 212A call at 1200 bit/s.
  Tried only with a modem that would also have taken V.22.

API changes:
- `V90M_ROLE_ORIGINATE` works (it gave `V90M_ENOTSUP` in 0.1.0) for V.21,
  V.22, V.22bis, V.32bis, V.34 and V.90; V.92 and Bell there still gave
  `V90M_ENOTSUP`.
- `v90m_cfg.send_ci` (calling: send CI before the answer tone), placed
  before `user`: the struct's layout changed.
- `V90M_END_NO_ANSWER_TONE`, `V90M_END_NO_JM`, `V90M_END_NO_COMMON`
  (appended, calling only).
- `V90M_MOD_BELL103` (0x0040), `V90M_MOD_BELL212A` (0x0080);
  `V90M_CONN_BELL103` = 8 and `V90M_CONN_BELL212A` = 9 (appended).
- The rate ceilings mean what we send (`max_down_bps`) and what we receive
  (`max_up_bps`) in either role; V.32bis takes the lower of the two both
  ways.
- `v90m_retrain` and `v90m_cleardown` in the calling role (V.22bis at 2400
  bit/s, V.32bis, V.34; cleardown in V.34 and V.90).
- `V90M_MEM_SIZE` 100 KiB -> 112 KiB.

Changed (answering role):
- The echo delay measurement and the retrain tone watch are one shared
  piece each (from v90d 0.4.1); the echo delay is looked for over a longer
  history.

## 0.1.0 (2026-11-16)

The answering modem of v90d as a library of its own, with a public API.

- Answering: V.8; V.92 and V.90 as the digital (server) side; V.34;
  V.32bis and V.32; V.22bis and V.22; V.21; callers without V.8 (the
  V.22bis answer sequence, V.32bis AA, V.21 after 8 s). Retrains in V.90,
  V.92, V.34 and V.32bis; rate renegotiation; cleardown in V.90, V.92 and
  V.34. Tried against real
  modems (a Conexant CX93001, a U.S. Robotics 5686 and a U.S. Robotics
  56K of 1998).
- V.14 start-stop framing and V.42 error control (LAPM, detection phase,
  start-stop fallback, breaks) with V.42bis and V.44 compression, as
  objects of their own on the modem's bit pump.
- API: create, or init in the caller's memory (`V90M_MEM_SIZE`, 100 KiB),
  reset, destroy; a configuration struct (role, modulations, law, linear
  receive, transmit level, power and rate ceilings, echo delay); block
  calls for G.711 codewords, a linear receive side, or linear both ways,
  any block length; events and a state poll; stats. The calling role gave
  `V90M_ENOTSUP`.
- Static and shared library, pkg-config file, `make install`; the
  `v90m-replay` tool that plays a recorded call into the modem; seven
  recordings of real calls as test fixtures.
