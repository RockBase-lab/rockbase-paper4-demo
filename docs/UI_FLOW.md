# UI interaction specification

## Design goals

- Demonstrate capability before implementation detail.
- Keep every screen readable in black and white without antialiasing.
- Reserve partial refresh for small, repeated state changes.
- Keep shutdown accessible without adding a dedicated settings screen.

## Navigation model

NM-EPD-420-BW: USER advances selection as soon as its debounced press is
detected. BOOT confirms on release, a 1.5-second BOOT hold returns or cancels,
and a 3-second USER hold requests global shutdown.

RockBase Paper4: DOWN advances on the press edge and UP reports on release (so
a hold can never also move the cursor), the AI key confirms on both a click and
a long press, a 1.5-second UP hold returns or cancels, and a 3-second DOWN hold
requests global shutdown.

The UI never compares raw key/action pairs. `ZectrixBoard::IsConfirm()`,
`IsBack()` and `IsShutdown()` own those meanings, so both boards share one set
of menu code and only the footer strings differ
(`components/zectrix_board/include/zectrix_ui_hints.h`).

The home menu contains:

1. **AUTO SHOWCASE** — unattended rotation of both display modes.
2. **DISPLAY GALLERY** — individual display demonstrations and measurements.
3. **4-GRAY LAB** — 2bpp four-level test scenes; present only when
   CONFIG_ZECTRIX_EPD_GRAY4 is set (on by default on RockBase Paper4).
4. **HARDWARE TESTS** — run all tests or choose one test.
5. **DEVICE INFO** — live board and power information.
6. **ABOUT & LICENSE** — Zectrix Lab original copyright, RockBase-IoT
	contribution attribution and MIT license.

After 15 seconds of home-screen inactivity, Auto Showcase starts. Any click
leaves the unattended sequence at the next safe point.

## Refresh policy

- Splash, page changes, scene reports and summaries use full 1bpp refresh.
- Menu selection and live test content use partial 1bpp refresh.
- After eight UI partial refreshes, the next update is promoted to full refresh.
- Test updates are throttled to 500 ms unless a PASS/FAIL state must be shown.
- Full black-and-white content uses a full 1bpp refresh as the baseline.

## Display gallery

Each scene displays content first, then an information page with refresh mode,
pixel format, frame-buffer bytes, measured duration and ESP-IDF result name.

| Scene | Initial operation | Animated operation |
| --- | --- | --- |
| Lighthouse | Full 1bpp image | None |
| Footprints | Full 1bpp snowy path | Six cumulative partial 1bpp steps |

## Hardware-test screen

A full-width strip below the page title shows all four tests and their
WAIT/RUN/PASS/FAIL state. The selected test uses an inverted cell. Instructions
and measurements use the full content width below the strip; exceptionally long
runtime values are shortened with an ellipsis instead of running off-screen.
Interactive tests use explicit operator prompts. Long BOOT cancels the active
test; long USER retains its global shutdown meaning. On RockBase Paper4 a long
UP cancels and a long DOWN shuts down, and the button test walks the keys the
board actually has (UP → DOWN → AI).

## Shutdown sequence

1. Perform a white full 1bpp refresh and wait for completion.
2. Power off the display through the driver.
3. Turn off the audio rail.
4. Enter deep sleep.
