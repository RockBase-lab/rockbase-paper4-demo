# Hardware test criteria

The test implementation is in `components/zectrix_self_test`. Interactive
tests time out after approximately 60 seconds unless stated otherwise.

| Test | PASS criterion | Operator setup |
| --- | --- | --- |
| Wi-Fi RF | Generic mode: at least one 2.4 GHz AP found. Qualification mode: configured SSID observed three consecutive times at or above the RSSI threshold. | Provide a 2.4 GHz AP; configure SSID and threshold for production use. |
| Audio | Generated AFSK sequence is played, recorded by the microphone and decoded successfully. | Use a reasonably quiet space; do not cover speaker or microphone. |
| Battery | Battery ADC on GPIO3 returns a valid voltage and percentage. Charger status GPIOs are not fitted on this board. | Connect a battery and enable the ADC path. |
| Buttons | Correct sequence `BOOT`, `USER` is received. USER triggers on press; BOOT triggers on release. Wrong input restarts the sequence. | Follow the on-screen prompt. |

## Controls during tests

- Hold BOOT for 1.5 seconds to cancel the current test and return.
- Hold USER for 3 seconds to request clear-and-shutdown.
- Run All records PASS/FAIL for each test and ends on a four-item summary.

## Production recommendations

Generic Wi-Fi scan is intended for demonstrations only. Set
`CONFIG_ZECTRIX_DEMO_RF_TARGET_SSID` and choose an RSSI threshold that matches
the fixture before using RF results for qualification.

The display test should be repeated after power cycling to verify SSD1683 reset
and differential refresh recovery.
