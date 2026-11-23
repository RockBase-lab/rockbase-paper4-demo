# RockBase Demo Partial-Refresh Animation

## Entry Point and Controls

The application version is `1.2.0`, defined by `version.txt` in the project root; the "About" page shows the firmware version.

Enter `DISPLAY GALLERY` and select `ROCKBASE DEMO / PARTIAL`.
The animation plays once; when it finishes, the scene information is shown, and pressing OK returns to the gallery where it can be played again.
During playback, a single press of any button or a long press of OK returns to the gallery; a long press of DOWN / USER still runs the original clear-screen power-off flow.
Button input is processed after the current synchronous refresh completes. `RUN ALL SCENES` also includes this animation.
The home-screen Auto Showcase keeps the original lighthouse and footprint loop.

![RockBase animation preview](../main/assets/rockbase_demo.png)

## Assets and Timing

- Screen: 400×300, 1bpp, row-major layout, MSB maps to the leftmost pixel, 1 = white, 0 = black.
- Content: 16 frames of a rotating crystal with wireless ripples; the final frame is the RockBase IoT brand end card.
- The first 16 frames target 600ms each; after the last frame's partial refresh completes, it stays for 3600ms.
- The asset timeline is 13.2 seconds. Full-refresh maintenance and hardware refreshes exceeding 600ms extend the actual on-device playback time;
  frames are never dropped, and no new refresh is issued while BUSY.
- The first frame uses a full refresh to establish the differential refresh baseline; all subsequent frames up to the final brand end card use partial refresh.
- Subsequent frames use `zectrix_epd_refresh_partial_1bpp` with the window covering the entire 400×300 frame;
  the static brand footer keeps identical pixels. Here "partial refresh" refers to the partial-refresh waveform, not a reduced video frame area.
- Under the current UC8176 / SE8340 test configuration, RockBase Demo temporarily allows 16 consecutive partial refreshes:
  frame 1 is a full refresh to establish the baseline, frames 2–17 are consecutive partial refreshes, and no full refresh is inserted before the brand end card.
  The player and the driver counter are adjusted in sync to prevent the driver from forcing an early full refresh after the tenth refresh.
  The driver's default 10-refresh policy is restored after normal completion, button exit, or refresh failure.
  This is a test setting for evaluating ghosting in this animation; the panel waveform is not modified.
- Each refresh duration is counted within the 600ms target frame interval; there is no additional fixed 600ms wait.
  On overrun, playback continues at the actual speed while still checking for exit events. The screen stays powered for the entire animation and is powered off on exit.

Serial log example format:

```text
RockBase frame 2/17 PARTIAL: refresh=480 ms, target=600 ms: ESP_OK
```

The 480ms in the example only illustrates the log format; it is not a measured device result.

## Resource Format and Rebuild

`main/assets/rockbase_demo.bin` is compiled into read-only Flash via ESP-IDF `EMBED_FILES`
and referenced directly during playback without allocating full video RAM. The file size is 255046 bytes.
Repeated static brand frames are merged into one frame with a longer dwell time.

The file header is 12 bytes: `ZRB1`, width, height, frame count, and a reserved field; the last four fields are uint16 little-endian.
Each frame contains a uint16 little-endian dwell time in milliseconds followed by 15000 bytes of raw bitmap.
Before powering on the panel, the player validates the magic number, dimensions, frame count, total length, reserved field, and non-zero frame durations.

Rebuild using the asset package confirmed in this task; no Pillow or video decoder is needed:

```powershell
python tools/prepare_rockbase_animation.py "rockbase_eink_screen_frames.zip"
idf.py build
```

First copy the delivered asset package to the project root, or replace the ZIP file name in the command with the actual path of the asset package.
The source material comes from `E:/产品/rock_demo_4x3.mp4` provided in this task, and the brand source image is
`E:/rockbase/rockbase/rockbase-iot-black.jpg`. The asset package corresponds exactly to the delivered black-and-white video.
The sources are recorded here for reference; this does not grant any usage rights to the source video or brand trademark.

## Verification

- After expanding the dwell times of the 17 embedded frames, they are byte-identical to the 22 600ms frame bitmaps of the delivered video.
- The current configuration is UC8176; the panel selection in `sdkconfig` is not changed.
- ESP-IDF 5.5.4 with the current UC8176 configuration builds successfully; the firmware descriptor version is `1.2.0`; `build/zectrix_epd_demo.bin`
  is 1194192 bytes, leaving 62% of the 3MiB application partition free.
- The conversion tool's duplicate-frame merging, bit polarity, invalid-input rejection, and long-dwell overflow protection all pass verification.
- On 2026-11-23, version `1.2.0` was flashed to COM12 (ESP32-S3); bootloader, application, and partition table hash verification passed.
  After reset, logs for RockBase frames 7–17 were captured: all PARTIAL, all returning ESP_OK,
  with about 860ms per frame; frames 16 and 17 did not trigger a full refresh, and the final brand frame target dwell was 3600ms.
  The log is saved at `output/rockbase_eink_400x300/com12_v1_2_0_after_flash.log` in the delivery directory.
  Ghosting, button interaction, and visual effects of the animation still require on-device observation following the steps below.

On-device check procedure:

1. Build the firmware for the actual panel configuration and flash it through the device's correct serial port.
2. Enter `DISPLAY GALLERY` -> `ROCKBASE DEMO / PARTIAL`.
3. Check black/white polarity, the 400×300 frame area, the crystal rotation order, and the fixed brand footer.
4. Record each frame's `refresh` duration; verify frame 1 is FULL and frames 2–17 are all PARTIAL.
5. Verify the final brand end card is sharp, stays for about 3.6 seconds, and then proceeds to the result page.
6. Replay to observe ghosting; verify single-press return, long-press OK return, and long-press USER clear-screen power-off separately.
