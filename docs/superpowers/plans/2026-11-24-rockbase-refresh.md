# RockBase Refresh Implementation Plan

> Execute inline with executing-plans; the user requested work in this checkout on a new branch.

**Goal:** Create comparable baseline/stream/window animation modes and collect timing evidence.
**Architecture:** Driver-local session state and timing; byte-aligned frame helpers shared by player and host tests.
**Tech Stack:** ESP-IDF 5.5.4, C++17, host g++, Python standard library.

- [x] Write host regression tests for framebuffer deltas, partial sessions, cadence promotion and transfer failures. Run before implementation and confirm failure.
- [x] Add `zectrix_epd_frame.h` for byte-aligned delta detection, row copies and packed extraction.
- [x] Extend `zectrix_epd.h`/`.cc` with opt-in profiles, timing, streaming/window transport and session invalidation. Preserve baseline defaults.
- [x] Extend `main/app_main.cc` gallery with STREAM and WINDOW, 400ms experimental cadence and per-frame measurements. Restore profile/limit on exit.
- [x] Add a standard-library log analyzer; document A/B/C hardware procedure and limits. Set version `1.2.1-test.1`.
- [x] Run `python3 tests/run_host_tests.py`; verify both panel builds and `git diff --check`. Record actual verification results.

Acceptance: host tests reconstruct all 17 embedded frames exactly; activation masks and reset/error paths pass; both firmware builds succeed. Do not claim optical or hardware speed improvements from compilation alone.

Outcome: host regressions and both final panel builds passed. Two COM19 resets
completed all three 17-frame comparisons. STREAM mean ~481ms vs baseline ~685ms.
User observed STREAM basically normal, WINDOW missing regions/ghosting. Final
RockBase entry selects STREAM; WINDOW requires explicit research opt-in and is
disabled by default. Final COM19 flash/hash and ordinary startup were verified.
See docs/refresh-results/README_zh.md for measured evidence and limits.
