# NM-EPD-420-BW EPD debugging and troubleshooting record

This document records two production-significant SSD1683/GYE042A87 display
failures found while porting the NM-EPD-420-BW demo. Keep it with any board
variant or driver changes: partial-refresh defects are often sensitive to panel
batch, temperature, supply stability and controller RAM state.

## Scope and known-good baseline

The guidance applies to the 400 x 300, black-and-white GYE042A87 panel driven
by SSD1683 on the NM-EPD-420-BW. The validated EPD connection is:

| Signal | GPIO | Note |
| --- | --- | --- |
| SCK | 2 | SPI2/FSPI, mode 0 |
| MOSI | 1 | Write-only display data |
| CS | 46 | Active low |
| DC | 4 | Command low, data high |
| RST | 5 | Active low |
| BUSY | 6 | High while the controller is busy; low when ready |

Image data is 1bpp, row-major and MSB first: `0` is black and `1` is white.
One full frame has `400 / 8 * 300 = 15000` bytes. A partial rectangle requires
byte-aligned `x` and `width`, and the payload length is:

$$
\text{payload bytes} = \frac{\text{width}}{8} \times \text{height}
$$

The driver source of truth is
`components/zectrix_epd/zectrix_epd.cc`; its public contract is in
`components/zectrix_epd/include/zectrix_epd.h`.

## Essential SSD1683 model

The SSD1683 maintains two image RAM banks:

| Command | Bank | Meaning during differential refresh |
| --- | --- | --- |
| `0x24` | current | Pixels requested for the next displayed state |
| `0x26` | previous | Pixels that represent the currently displayed state |

For a differential partial update, `0x24` must contain the new rectangle while
`0x26` contains the old rectangle. After the controller completes the update,
both banks must be made equal to the new state before the next partial update.
The controller does not automatically perform this copy.

```text
full refresh:    write full frame to 0x26 -> write full frame to 0x24 -> update
partial refresh: write new patch to 0x24 -> partial update completes
                 -> write patch to 0x24 -> write patch to 0x26
```

Only the target rectangle is written during partial synchronization. The RAM
window and cursor must be set again before each bank write because the SSD1683
address counter advances as data is sent.

## Incident 1: incomplete footprints and rectangular corruption

### Symptoms

The full snow-path background renders correctly, but the footprint animation
has one or more of these failures:

- earlier footprints disappear or are only partly visible;
- a later footprint is malformed;
- large rectangular blocks of black/gray noise appear near a footprint;
- the defect is more obvious on a slower panel even though the same firmware
  works on a faster panel.

### Six-frame asset validation

The generated `main/assets/footprint_animation.bin` was verified to contain six
valid, in-bounds, byte-aligned frames. Its patch payloads are only `160` to
`270` bytes, not a full-screen image.

### First cause: stale previous RAM

An earlier driver version only wrote each new patch to `0x24` and launched the
partial waveform. `0x26` retained the original background for changed windows.
Each following differential refresh then compared its new data with stale old
data, so earlier footprints could be damaged or disappear.

The fix is the post-refresh synchronization described in the SSD1683 model.
The software shadow buffer must be updated only after all controller writes
succeed; otherwise invalidate it and require a full refresh.

### Second cause: partial payload treated as a full frame

The first attempt to synchronize both banks reused a helper that always sent
`ZECTRIX_EPD_1BPP_FRAME_BYTES` (`15000`) bytes. That helper was called with a
partial-frame pointer whose valid data was only `160` to `270` bytes.

This caused an out-of-bounds read from the partial buffer. The SPI driver then
transmitted unrelated memory as display pixels, producing the characteristic
large rectangular noise blocks. A faster panel could appear to tolerate the
defect, but this was undefined behavior rather than a valid timing difference.

The corrective rule is strict:

```text
Full-frame bank write:  15000 bytes
Partial bank write:     rect.width / 8 * rect.height bytes
```

`WriteImageBank()` now accepts an explicit byte count. Full refresh passes
`15000`; partial `0x24`/`0x26` synchronization passes `pixels_size`.

## Implementation invariants

Do not change partial-refresh code without preserving all of these invariants:

1. A successful full refresh is required before the first partial refresh.
2. Full refresh writes the same complete frame to `0x26` and `0x24`.
3. A partial patch is tightly packed; its rows have no full-screen stride.
4. `rect.x` and `rect.width` are multiples of eight and the rectangle is inside
   the 400 x 300 panel.
5. Set the RAM area before every data transfer to a bank.
6. For a partial update, write the new patch to `0x24`, trigger `0x22 = 0xFC`
   followed by `0x20`, and wait for BUSY to become low.
7. Only after a successful update, copy exactly that patch size into both
   controller banks for the next differential update.
8. If any command, transfer, or BUSY wait fails, set `shadow_valid` false and
   perform a full refresh before permitting another partial refresh.
9. Do not power off or reset the panel while BUSY is high.
10. Limit repeated partial refreshes and periodically do a full refresh to
    reduce normal e-paper ghosting.

## Investigation workflow

Use this sequence before changing waveforms or disabling safeguards.

### 1. Capture the serial log

Record the last EPD log before failure and the whole reset/panic section.
Useful strings include:

```text
zectrix_epd
BUSY timeout
full refresh finished
partial refresh finished
Guru Meditation
Brownout detector
Task watchdog
Backtrace
rst:
```

Classify the reset from evidence. An `ESP_ERROR_CHECK failed` line followed by
`abort()` is an application policy failure; it must not be diagnosed as a power
or watchdog failure without independent evidence.

### 2. Separate full and partial behavior

Run the gallery scenes independently after a power cycle:

1. `FULL REFRESH / 1BPP`: the lighthouse must be complete and stable.
2. `PARTIAL / FOOTPRINTS`: the snow path must render fully, then all six
   footprints must accumulate without rectangles, missing pixels or loss of
   prior footprints.
3. Repeat the footprint scene several times. It should either remain correct or
   intentionally promote to a full refresh at the configured partial limit.

If full refresh fails, investigate pinout, power, BUSY and controller startup
first. If full refresh passes but partial fails, inspect RAM-bank sequencing,
window geometry and payload sizes before changing hardware.

### 3. Validate rectangle metadata and asset format

`footprint_animation.bin` is structured as:

```text
8-byte header:  "ZFP1", uint16 step_count, uint16 reserved
per step:       <HHHHBBH> x, y, width, height, foot, reserved, data_size
                data_size bytes of 1bpp patch data
```

For every step, verify:

```text
x % 8 == 0
width % 8 == 0
x + width <= 400
y + height <= 300
data_size == width / 8 * height
```

`tools/prepare_footprint_animation.py` generates the asset and is the reference
for this format. An asset that passes these checks should not be blamed for
rectangular noise until driver transfer lengths have also been verified.

### 4. Audit every outgoing data length

For each display transfer, log or inspect the command, configured window and
byte count. The expected sequence for a patch is:

```text
set window -> 0x24 -> patch_size bytes -> partial update -> wait BUSY
set window -> 0x24 -> patch_size bytes
set window -> 0x26 -> patch_size bytes
```

Never infer a payload length from the buffer type or use a full-screen constant
for a patch pointer. This check catches the most damaging class of corruption
before it becomes panel-dependent.

### 5. Compare a slow and fast panel correctly

Use the same board, power source, firmware, room condition and test scene where
possible. Record full and partial durations for each panel. A slower BUSY
release may reflect panel characteristics or temperature; it is not proof that
the byte protocol should change. Only change timing after the software data
contract is proven correct.

If corruption remains after passing the data checks, inspect:

- panel temperature and whether the selected fast waveform is appropriate;
- stable 3.3 V supply during booster activity;
- FPC seating and damage;
- RST, CS, DC, SCK and MOSI signal integrity with a logic analyzer;
- BUSY polarity and its release after each `0x20` activation;
- the exact panel/controller variant against its vendor initialization and
  waveform documentation.

## Regression checklist

Run this list after modifying the EPD driver, panel pin map, asset generator,
SPI configuration, timeout values, or power sequencing.

| Check | Pass condition |
| --- | --- |
| Build | `idf.py build` completes for `esp32s3`. |
| Cold boot | Splash full refresh completes without reset. |
| Full refresh | Lighthouse is complete, correctly oriented and stable. |
| Partial animation | All six footprints remain complete after the final step. |
| Repetition | Run the partial scene repeatedly on at least two panels when available. |
| Timing | Record and retain full/partial log durations for each tested panel. |
| Failure behavior | In a controlled test, verify a timeout is logged and not misclassified. |
| Recovery | After a failed partial update, a full refresh restores a clean baseline. |

## Do not use these shortcuts

- Do not disable BUSY waits or raise the timeout indefinitely to hide a stuck
  controller.
- Do not disable brownout detection to conceal an EPD power problem.
- Do not continue partial updates after a timeout or transfer error.
- Do not assume a visually acceptable fast panel proves pointer bounds or RAM
  synchronization are correct.
- Do not use a full-frame byte count for a partial buffer.
- Do not treat normal e-paper ghosting as proof of a RAM corruption fault;
  confirm it with repeated, deterministic scenes and transfer-length checks.

## Related documents

- [EPD API](EPD_API.md): public lifecycle and buffer contract.
- [Hardware map](HARDWARE.md): validated NM-EPD-420-BW wiring.
- [Quick start](QUICK_START.md): build, flash and serial monitoring commands.
- [Test criteria](TEST_CRITERIA.md): hardware validation expectations.