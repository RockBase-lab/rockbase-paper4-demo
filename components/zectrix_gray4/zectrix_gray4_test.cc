#include "zectrix_gray4_test.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "esp_log.h"
#include "esp_timer.h"
#include "zectrix_gray4_canvas.h"

namespace {

constexpr char kTag[] = "gray4_test";
constexpr int kHeaderHeight = 32;

// A single 30 KB canvas is enough: scenes are built one at a time.
ZectrixGray4Canvas& Canvas() {
    static ZectrixGray4Canvas canvas;
    return canvas;
}

uint8_t ContrastFor(uint8_t level) {
    return level < ZECTRIX_EPD_GRAY4_LIGHT ? ZECTRIX_EPD_GRAY4_WHITE
                                           : ZECTRIX_EPD_GRAY4_BLACK;
}

void DrawHeader(const char* title) {
    Canvas().FillRect(0, 0, ZectrixGray4Canvas::kWidth, kHeaderHeight,
                      ZECTRIX_EPD_GRAY4_BLACK);
    Canvas().Text(10, 8, title, 1, ZECTRIX_EPD_GRAY4_WHITE);
}

void DrawFooter(const char* text) {
    constexpr int kFooterTop = ZectrixGray4Canvas::kHeight - 22;
    Canvas().Line(0, kFooterTop - 4, ZectrixGray4Canvas::kWidth - 1,
                  kFooterTop - 4, ZECTRIX_EPD_GRAY4_BLACK);
    Canvas().Text(8, kFooterTop, text, 1, ZECTRIX_EPD_GRAY4_BLACK);
}

// Orientation / bit-order / polarity reference. If the image is mirrored,
// rotated or inverted on the new panel this screen makes it obvious.
void BuildAlignment() {
    ZectrixGray4Canvas& c = Canvas();
    c.Clear(ZECTRIX_EPD_GRAY4_WHITE);
    c.Rect(0, 0, ZectrixGray4Canvas::kWidth, ZectrixGray4Canvas::kHeight,
           ZECTRIX_EPD_GRAY4_BLACK);
    c.Rect(1, 1, ZectrixGray4Canvas::kWidth - 2,
           ZectrixGray4Canvas::kHeight - 2, ZECTRIX_EPD_GRAY4_BLACK);

    // Corner blocks: 36x36 filled black squares.
    c.FillRect(6, 6, 36, 36, ZECTRIX_EPD_GRAY4_BLACK);
    c.FillRect(358, 6, 36, 36, ZECTRIX_EPD_GRAY4_BLACK);
    c.FillRect(6, 258, 36, 36, ZECTRIX_EPD_GRAY4_BLACK);
    c.FillRect(358, 258, 36, 36, ZECTRIX_EPD_GRAY4_BLACK);

    // Diagonal and centre cross.
    c.Line(0, 299, 399, 0, ZECTRIX_EPD_GRAY4_BLACK);
    c.Line(200, 120, 200, 180, ZECTRIX_EPD_GRAY4_BLACK);
    c.Line(160, 150, 240, 150, ZECTRIX_EPD_GRAY4_BLACK);

    // Edge markers: TOP must be up, L must be left.
    c.TextCentered(48, "TOP", 1, ZECTRIX_EPD_GRAY4_BLACK);
    c.TextCentered(240, "BOTTOM", 1, ZECTRIX_EPD_GRAY4_BLACK);
    c.Text(52, 146, "L", 1, ZECTRIX_EPD_GRAY4_BLACK);
    c.Text(340, 146, "R", 1, ZECTRIX_EPD_GRAY4_BLACK);

    // 50% checkerboard: reveals 1px bit packing and level pairing.
    c.DitherRect(150, 196, 100, 64, ZECTRIX_EPD_GRAY4_BLACK,
                 ZECTRIX_EPD_GRAY4_WHITE, 8);

    // Single-pixel steps in each level, to see level boundaries side by side.
    for (int level = 0; level < 4; ++level) {
        c.FillRect(20 + level * 12, 210, 6, 50, static_cast<uint8_t>(level));
    }
    c.Rect(18, 208, 54, 54, ZECTRIX_EPD_GRAY4_BLACK);
}

void BuildLevels() {
    ZectrixGray4Canvas& c = Canvas();
    static constexpr const char* kLabels[4] = {
        "L0 BLACK  00", "L1 DARK   01", "L2 LIGHT  10", "L3 WHITE  11"};
    c.Clear(ZECTRIX_EPD_GRAY4_WHITE);
    DrawHeader("4-LEVEL GRAY / SE8340");
    for (int level = 0; level < 4; ++level) {
        const int top = 36 + level * 58;
        const uint8_t value = static_cast<uint8_t>(level);
        c.FillRect(0, top, ZectrixGray4Canvas::kWidth, 54, value);
        c.Text(12, top + 19, kLabels[level], 1, ContrastFor(value));
        // Reference swatch at the right edge, two levels apart.
        c.FillRect(360, top + 9, 30, 36, static_cast<uint8_t>(3 - level));
        c.Rect(360, top + 9, 30, 36, ContrastFor(value));
    }
    DrawFooter("00=BLACK 01=DARK 10=LIGHT 11=WHITE");
}

void BuildRamp() {
    ZectrixGray4Canvas& c = Canvas();
    c.Clear(ZECTRIX_EPD_GRAY4_WHITE);
    DrawHeader("RAMP / DITHER");
    static constexpr const char* kLabels[4] = {"L0", "L1", "L2", "L3"};

    // Upper half: the four real levels, each with a 1px vertical line so thin
    // features are checked on every background.
    for (int level = 0; level < 4; ++level) {
        const uint8_t value = static_cast<uint8_t>(level);
        const int left = level * 100;
        c.FillRect(left, 36, 100, 104, value);
        c.Text(left + 8, 42, kLabels[level], 1, ContrastFor(value));
        c.Line(left + 50, 60, left + 50, 130, ContrastFor(value));
        c.Line(left + 52, 60, left + 52, 130, ContrastFor(value));
    }

    // Lower half: eight ordered-dither half steps between adjacent levels.
    for (int step = 0; step < 8; ++step) {
        const uint8_t low = static_cast<uint8_t>(step / 2);
        const uint8_t high = static_cast<uint8_t>(std::min(3, step / 2 + 1));
        const int amount = (step & 1) == 0 ? 8 : 13;
        c.DitherRect(step * 50, 152, 50, 104, low, high, amount);
        c.Line(step * 50, 152, step * 50, 255, ZECTRIX_EPD_GRAY4_BLACK);
        char label[8];
        std::snprintf(label, sizeof(label), "%u/%u", low, high);
        c.Text(step * 50 + 6, 240, label, 1, ZECTRIX_EPD_GRAY4_BLACK);
    }
    DrawFooter("TOP: 4 PURE LEVELS   BOTTOM: 8 BAYER STEPS");
}

void BuildText() {
    ZectrixGray4Canvas& c = Canvas();
    c.Clear(ZECTRIX_EPD_GRAY4_WHITE);
    DrawHeader("TEXT / LEGIBILITY");
    static constexpr const char* kSamples[3] = {
        "Hamburgefonstiv 0123456789",
        "Hamburgefonstiv 0123456789",
        "Hamburgefonstiv 0123456789"};
    static constexpr const char* kLevelNames[3] = {"L0", "L1", "L2"};
    for (int level = 0; level < 3; ++level) {
        const int top = 36 + level * 26;
        c.Text(8, top, kLevelNames[level], 1, ZECTRIX_EPD_GRAY4_BLACK);
        c.Text(40, top, kSamples[level], 1, static_cast<uint8_t>(level));
    }
    // White text needs a dark field to be visible at all.
    c.FillRect(0, 116, ZectrixGray4Canvas::kWidth, 26, ZECTRIX_EPD_GRAY4_BLACK);
    c.Text(8, 122, "L3", 1, ZECTRIX_EPD_GRAY4_WHITE);
    c.Text(40, 122, "Hamburgefonstiv 0123456789", 1, ZECTRIX_EPD_GRAY4_WHITE);

    // Body text at the two intermediate levels: the practical readability test.
    static constexpr const char* kBody[3] = {
        "The 4-level waveform trades refresh time and contrast for",
        "two extra tones. Body text at L1 and L2 should stay readable",
        "at normal viewing distance without a front light."};
    int top = 156;
    for (int level = 1; level <= 2; ++level) {
        for (const char* line : kBody) {
            c.Text(8, top, line, 1,
                   static_cast<uint8_t>(level));
            top += 18;
        }
        top += 8;
    }
    DrawFooter("JUDGE L1/L2 STROKE CONTRAST AND EDGE CRISPNESS");
}

void BuildGhosting() {
    ZectrixGray4Canvas& c = Canvas();
    c.Clear(ZECTRIX_EPD_GRAY4_LIGHT);
    DrawHeader("GHOSTING / UNIFORMITY");

    // Worst case for the waveform: 1px black/white checkerboard.
    c.DitherRect(20, 40, 360, 48, ZECTRIX_EPD_GRAY4_BLACK,
                 ZECTRIX_EPD_GRAY4_WHITE, 8);
    c.Rect(20, 40, 360, 48, ZECTRIX_EPD_GRAY4_BLACK);

    c.TextCentered(104, "PRIOR IMAGE RESIDUE?", 1, ZECTRIX_EPD_GRAY4_BLACK);

    // Four horizontal fields: any level that drifts or ghosts shows up here.
    for (int level = 0; level < 4; ++level) {
        c.FillRect(20, 128 + level * 26, 360, 24,
                   static_cast<uint8_t>(level));
    }
    c.Rect(20, 128, 360, 104, ZECTRIX_EPD_GRAY4_BLACK);
    DrawFooter("RUN ALL: CHECK RESIDUE OF THE PREVIOUS SCENE");
}

void Build(zectrix_gray4_scene_t scene) {
    switch (scene) {
        case ZECTRIX_GRAY4_SCENE_ALIGNMENT: BuildAlignment(); break;
        case ZECTRIX_GRAY4_SCENE_LEVELS: BuildLevels(); break;
        case ZECTRIX_GRAY4_SCENE_RAMP: BuildRamp(); break;
        case ZECTRIX_GRAY4_SCENE_TEXT: BuildText(); break;
        default: BuildGhosting(); break;
    }
}

}  // namespace

const char* zectrix_gray4_scene_name(zectrix_gray4_scene_t scene) {
    switch (scene) {
        case ZECTRIX_GRAY4_SCENE_ALIGNMENT: return "ALIGNMENT";
        case ZECTRIX_GRAY4_SCENE_LEVELS: return "LEVEL BARS";
        case ZECTRIX_GRAY4_SCENE_RAMP: return "RAMP + DITHER";
        case ZECTRIX_GRAY4_SCENE_TEXT: return "TEXT";
        case ZECTRIX_GRAY4_SCENE_GHOSTING: return "GHOSTING";
        default: return "UNKNOWN";
    }
}

esp_err_t zectrix_gray4_render(zectrix_epd_handle_t epd,
                               zectrix_gray4_scene_t scene,
                               int64_t* elapsed_ms) {
    if (epd == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    if (scene < 0 || scene >= ZECTRIX_GRAY4_SCENE_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }
    Build(scene);

    const int64_t start_us = esp_timer_get_time();
    esp_err_t err = zectrix_epd_power_on(epd);
    if (err == ESP_OK) {
        err = zectrix_epd_refresh_full_4gray(epd, Canvas().data(),
                                             Canvas().size());
    }
    const esp_err_t off = zectrix_epd_power_off(epd);
    if (elapsed_ms != nullptr) {
        *elapsed_ms = (esp_timer_get_time() - start_us) / 1000;
    }
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "scene %s failed: %s", zectrix_gray4_scene_name(scene),
                 esp_err_to_name(err));
    }
    return err == ESP_OK ? off : err;
}
