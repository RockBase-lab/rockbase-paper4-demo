# Third-party notices

This project is distributed under the MIT License. The following third-party
software or assets retain their own licenses.

## Upstream origin

This project is a fork of the ZECTRIX NOTE4 e-paper reference demo,
<https://github.com/itopinion/zectrix-note4-epd-demo>, taken at commit
`ca285c9` ("Publish ZECTRIX NOTE4 E-Paper reference demo"). Zectrix Lab
publishes that repository under the MIT License, and this fork keeps the
upstream `LICENSE`, `THIRD_PARTY_NOTICES.md`, `CONTRIBUTING.md` and
`licenses/TRMNL_FONT_LICENSE.txt`. The original
`Copyright (c) 2026 Zectrix Lab` line is retained in `LICENSE` and in
`components/zectrix_epd/LICENSE`, as the MIT License requires for every copy
or substantial portion of the software.

The fork replaces the SSD2683 panel path and the NOTE4 pin map with the
NM-EPD-420-BW and RockBase Paper4 hardware, and adds the UC8176 and 4-level
paths. The upstream `components/zectrix_epd/private_include/ssd2683_waveform.h`
is not part of this fork and is not redistributed here.

## Publisher and copyright holder

This repository is published under the `RockBase-lab` GitHub account.
`RockBase-lab` is a publishing account operated by RockBase-IoT and is not a
separate licensor: copyright in RockBase-IoT's modifications and contributions
is held by RockBase-IoT and is recorded in `LICENSE` alongside the original
Zectrix Lab notice. RockBase-iot is the company and brand; `RockBase-lab` is
the account that hosts the public repositories, including
<https://github.com/RockBase-lab/NM-EPD-420>.

## TRMNL16 Regular

The embedded ASCII bitmap table in
`components/zectrix_demo_ui/font/zectrix_ascii_font_8x16.h` was rasterized from
TRMNL16 Regular by Heavyweight Digital Type Foundry. The font is licensed under
the SIL Open Font License, Version 1.1, included at
`licenses/TRMNL_FONT_LICENSE.txt`. The bitmap table is a Modified Version under
that license and is not distributed under the TRMNL16 name.

## Espressif ESP-IDF

ESP-IDF is provided by Espressif Systems under its respective open-source
licenses. It is a build dependency and is not copied into this project.

## Espressif esp_codec_dev

The audio codec abstraction is obtained through ESP-IDF Component Manager as
`espressif/esp_codec_dev`. Its license file is delivered with the downloaded
component in `managed_components/espressif__esp_codec_dev/LICENSE`.

## Waveshare 4-level (4-gray) waveform table

The 233-byte 4-level LUT in `components/zectrix_epd/zectrix_epd.cc`
(`kDefaultGray4Lut`) is taken from Waveshare's MIT-licensed 4.2 inch e-Paper V2
driver (`EPD_4in2_V2.c`, `LUT_ALL`), https://github.com/waveshare/e-Paper. It is
used as a starting waveform for 400x300 UC8176-class panels and can be replaced
at run time through `zectrix_epd_set_gray4_lut()`.

## Demonstration artwork

The lighthouse, snowy-path and mountain images in `main/assets` were created
for the Zectrix hardware demonstration and are distributed with this project
under the project MIT License by Zectrix Lab.

## Product and brand references

The RockBase Demo assets (`main/assets/rockbase_demo.bin` and its PNG preview)
were prepared for this demonstration from the project owner's supplied
`rock_demo_4x3.mp4` reference and RockBase IoT brand artwork. Their provenance
and conversion procedure are recorded in `docs/rockbase-demo.md`. Brand artwork
and names remain subject to their owners' rights; this notice grants no
additional trademark rights or separate license to the supplied source video.

RockBase-iot, NM-EPD-420-BW and links to the RockBase-lab repositories are used
only to identify the target hardware and its public reference material. They
do not transfer copyright between Zectrix Lab and RockBase-IoT, grant trademark
rights, or imply that either party endorses the other. RockBase-IoT's copyright
in its modifications and contributions is recorded alongside the original
Zectrix Lab copyright notice in the project MIT License.

ZECTRIX, NOTE4 and NOTE4C are marks of their respective owner. This project is
not an official Zectrix product and is not endorsed by Zectrix Lab; the MIT
License grants no trademark rights. Those names appear only to identify the
upstream project this fork derives from and the hardware it was written for.

## Redistributing firmware images

The MIT License requires the copyright notice and permission notice to travel
with every copy or substantial portion of the software. A merged or packaged
firmware image built from this project embeds the Zectrix Lab demonstration
artwork, the TRMNL16 bitmap table and the Waveshare 4-level waveform table, so
ship `LICENSE`, `THIRD_PARTY_NOTICES.md` and `licenses/TRMNL_FONT_LICENSE.txt`
alongside any firmware binary you distribute.
