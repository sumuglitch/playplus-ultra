# PLAY+ Ultra ECO 1.1.0 ART — 30 PLAY values

Experimental Digitakt MK1 OS 1.54 source candidate. Based on 1.0.0 ECO ART; no mode or UI behavior changes. Existing IDs 0–17 are unchanged; IDs 18–29 add 12 distinct one-shot artistic modes. The source retains nearest-neighbor playback and short-crossfade CRWL. The new modes use the existing LOOP parameter (0–120, quantized internally to 16 control bins); the other SRC controls remain as before. No extra voice state or sample buffers. Playback respects the selected region and ends at its boundary. Abrupt transitions, DC offset, quantization and aliasing are intentional artistic effects in some modes; use the Digitakt filter/level to control them.

| ID | Mode | LOOP control | Sound |
|---:|---|---|---|
|18|MOSA|HOLD, 2–32 frames|Sample-and-hold pixelation, digital mosaic|
|19|FOLD|FOLD, 2x/4x/8x/16x|Bipolar wavefolding, metallic harmonic expansion|
|20|BITS|BITS, 15–2 bits|Signed bit-depth quantization|
|21|DIFF|EDGE, four mix settings|First-difference transient extraction, skeletal percussion|
|22|SLEW|SLEW, eight limits|Slew-rate distortion, angular liquid shapes|
|23|FLIP|RATE, 1–8 blocks/half cycle|Alternating polarity modulation, square-wave sidebands|
|24|RECT|RECT, four settings|Half-wave to full-wave rectification, asymmetrical harmonics and possible DC|
|25|DENT|KNEE, stepped|Piecewise compression, dense flattened peaks|
|26|PALM|CELL, 32–4096 samples|Alternating mirrored source segments, micro-reversals|
|27|DUBL|TAP, 32–4096 samples|Alternating dry and half-level delayed source tap every 8 blocks; no real feedback/delay history|
|28|SWNG|SWNG, stepped depth|Unequal slow/fast rate cycle, 96 slow + 32 fast blocks, about 85 ms at 48 kHz|
|29|PULS|THRS, stepped|Ternary amplitude comparator, pulse/noise abstraction|

## Optimization in 1.1
- Common ART transform loops use one prebiased source pointer and one Q16 index; zero-origin fallback retains safe addressing. Stateless stationary transforms compute one value per block. DIFF uses one read at zero rate; SLEW retains its stateful recurrence. FLIP separates polarity once per block; RECT precomputes the shift; FOLD and RING triangle use exact bit folding.
- PING keeps transport and direction local in boundary loops. VARI/SWEL/DRNK have a small isolated motion renderer. Stationary SCRB skips its DC-blocker recurrence when the recurrence is at a fixed point. Stationary ROLL computes one output value. HALF reuses a stationary source read, retaining both filters.
- CRWL overlap uses block-relative heads when both heads and transport are interior; the short-blend curve and head resets are unchanged. STUT/SKIP have dedicated exact jump-crossfade paths sharing source indices when phases align. ORBT skips silent reads and advances its clock in bulk when the source has ended and no event occurs. Existing silent/finished voice bypasses retained.
- Exact fractional interior checks and final-frame checks avoid conservative scalar fallbacks; no added voice state, sample buffers, imports or patch sites. Non-aliasing contracts are applied only to independent voice/output/sample storage. No stock DSP bypass or changes to the firmware adapter.

## Host validation and timing
Run `./verify.sh` with Clang. See `test-results.txt`. ASan and UBSan pass for all existing tests plus 5,111,808 blocks (163,577,856 samples) compared against unchanged 1.0 source and 425,984 targeted blocks (13,631,488 samples). Both output and all voice state bytes match. Additional legacy 0.9 differential and independent ART scalar tests retained. All 65,536 triangle phases checked. This is finite test coverage, not proof of equivalence or bug freedom.

`benchmark-1.1.csv` reports paired, alternating nine-run medians on the host (Clang -O2, vectorization disabled, CPU affinity pinned during the run), ns per 32-frame voice block. Both versions use identical workloads. Stable all-mode mix 49.40 -> 45.30 ns (-8.29%); modulated all-mode mix 43.85 -> 40.04 ns (-8.70%); short-region boundary all-mode mix 51.65 -> 40.09 ns (-22.38%). ART mix stable/modulated -16.11%/-14.61%. CRWL stable/modulated -33.40%/-24.41%; boundary +7.64% time. PING boundary -62.26%; stable SCRB -70.92% (fixed-point/DC equilibrium-heavy workload). Some other modes regress (e.g. modulated VARI, SKIP, ROLL). Timing varies between runs and is not ColdFire cycle data or a worst-case bound. Boundary workload includes frequent retriggers, short regions, zero/max rate and already completed voices. Host object text 21,067 -> 24,495 bytes; data 428 B and BSS 1,168 B unchanged. Source-level code expansion trades footprint for cheaper hot paths. No claim of global or theoretical optimality.

## Integration and build
Same mode IDs, UI tables, firmware adapter, dependencies, three patch sites and event subscriptions as 1.0. The build kit downloads pinned dependencies, checks source hashes and original firmware fingerprint, builds and lints with the official SDK, and cleans temporary files. Offline preflight is tested, full target build is not. No new compiled .elemod produced here. Production release gate NOT PASSED: actual ColdFire compilation and disassembly, DigiEmu worst-case cycle budget, TELOS runtime, OLED range, p-locks and project persistence still need target verification. Existing stock DSP still renders beneath the custom engine; skipping it without confirming its state side effects is not safe. Keep prior version for rollback; do not enable two play-dt mods together. Back up projects before testing.

Original integration: JohanStache (GPL-2.0-or-later); see LICENSE.
