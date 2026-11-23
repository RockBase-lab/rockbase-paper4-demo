#ifndef ZECTRIX_GRAY4_TEST_H_
#define ZECTRIX_GRAY4_TEST_H_

#include <cstdint>

#include "esp_err.h"
#include "zectrix_epd.h"

/** Test patterns for validating 4-level output on a 2bpp panel. */
typedef enum {
    /** Frame, corner blocks, diagonal and centre cross: orientation, bit
     *  order and polarity in one screen. */
    ZECTRIX_GRAY4_SCENE_ALIGNMENT = 0,
    /** The four levels as flat bands with labels. */
    ZECTRIX_GRAY4_SCENE_LEVELS = 1,
    /** Pure levels next to ordered-dither half steps. */
    ZECTRIX_GRAY4_SCENE_RAMP = 2,
    /** The same text at every level, for legibility judgement. */
    ZECTRIX_GRAY4_SCENE_TEXT = 3,
    /** Uniform fields and worst-case patterns, for ghosting inspection. */
    ZECTRIX_GRAY4_SCENE_GHOSTING = 4,
    ZECTRIX_GRAY4_SCENE_COUNT = 5,
} zectrix_gray4_scene_t;

/** Short upper-case label for the menu / info screen. */
const char* zectrix_gray4_scene_name(zectrix_gray4_scene_t scene);

/**
 * Render one test scene and push it to the panel.
 *
 * Powers the panel on, uploads the 4-level LUT, refreshes and powers down
 * again, so the driver is left in its idle state. elapsed_ms (optional)
 * receives the wall clock time spent on power-on + refresh + power-off.
 */
esp_err_t zectrix_gray4_render(zectrix_epd_handle_t epd,
                               zectrix_gray4_scene_t scene,
                               int64_t* elapsed_ms);

#endif  // ZECTRIX_GRAY4_TEST_H_
