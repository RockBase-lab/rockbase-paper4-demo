# RockBase partial refresh experiment

User authorized direct implementation on a new test branch after the refresh research.
Keep the existing panel selection, OTP waveform and baseline animation available.
Add STREAM (full-bank updates, retained clock) and WINDOW (same update control,
byte-aligned changed-region transfers). Both use 0xFC instead of baseline 0xFF;
0xFC still requests analog disable, so it must not be described as keeping the
analog supply on. Only omit the separate C0 preactivation once a successful
experimental partial has established the continuous session. First partial
after reset/full/profile change starts with the original C0 preactivation.

Preserve the old/new framebuffer invariant: old region is written before any
shadow merge, new region before activation. Any failure invalidates the baseline.
Full refresh, power changes and profile changes reset the session. Periodic
full refresh must include the requested new patch (the old implementation lost it).

Playback: same 17 source frames; first full, following 16 partial including the
brand frame. Baseline keeps 600ms timing. Experimental modes target at most
400ms between moving frames, with no overlap while BUSY and full final hold.
Identical frames skip physical refresh in experimental modes. No inter-frame
cleanup flash is added. Restore default profile and cadence on all exits.

Measure total, setup, old/new RAM, merge and activation/BUSY time, bytes,
window area and pixel transitions. Host tests verify exact framebuffer
reconstruction, window bounds, session masks, cadence promotion and error
recovery. Build both panel configurations. Hardware speed and ghosting remain
unverified until tested on the actual panel; no speculative LUT is uploaded.

## Hardware outcome and final selection

Two COM19 comparisons showed ~29.7% lower mean driver time with STREAM.
The user confirmed its display was basically normal. WINDOW showed missing
regions and ghosting despite successful transport, so it is unqualified and its
menu/autorun entry is disabled by default behind WINDOW_EXPERIMENT. The final
RockBase Demo defaults to STREAM, with a separately labeled BASELINE comparison.
No optical fix for WINDOW is claimed. Automatic comparison remains off at boot.
