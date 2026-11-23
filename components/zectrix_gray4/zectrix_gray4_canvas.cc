#include "zectrix_gray4_canvas.h"

#include <algorithm>
#include <cstdlib>

#include "zectrix_ascii_font_8x16.h"

namespace {

// 4x4 ordered dither matrix, used to synthesise half-steps between the four
// real gray levels.
constexpr uint8_t kBayer4[4][4] = {
    {0, 8, 2, 10},
    {12, 4, 14, 6},
    {3, 11, 1, 9},
    {15, 7, 13, 5},
};

}  // namespace

void ZectrixGray4Canvas::Clear(uint8_t level) {
    level &= 0x03;
    pixels_.fill(static_cast<uint8_t>(level * 0x55));
}

void ZectrixGray4Canvas::Pixel(int x, int y, uint8_t level) {
    if (x < 0 || x >= kWidth || y < 0 || y >= kHeight) {
        return;
    }
    const int shift = 6 - 2 * (x & 3);
    const uint8_t mask = static_cast<uint8_t>(0x03U << shift);
    uint8_t& byte = pixels_[static_cast<size_t>(y) * kStride + x / 4];
    byte = static_cast<uint8_t>((byte & ~mask) |
                                (static_cast<uint8_t>(level & 0x03) << shift));
}

void ZectrixGray4Canvas::FillRect(int x, int y, int width, int height,
                                  uint8_t level) {
    const int left = std::max(0, x);
    const int top = std::max(0, y);
    const int right = std::min(kWidth, x + width);
    const int bottom = std::min(kHeight, y + height);
    for (int py = top; py < bottom; ++py) {
        for (int px = left; px < right; ++px) {
            Pixel(px, py, level);
        }
    }
}

void ZectrixGray4Canvas::Rect(int x, int y, int width, int height,
                              uint8_t level) {
    Line(x, y, x + width - 1, y, level);
    Line(x, y + height - 1, x + width - 1, y + height - 1, level);
    Line(x, y, x, y + height - 1, level);
    Line(x + width - 1, y, x + width - 1, y + height - 1, level);
}

void ZectrixGray4Canvas::Line(int x0, int y0, int x1, int y1, uint8_t level) {
    const int dx = std::abs(x1 - x0);
    const int sx = x0 < x1 ? 1 : -1;
    const int dy = -std::abs(y1 - y0);
    const int sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    while (true) {
        Pixel(x0, y0, level);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        const int twice = error * 2;
        if (twice >= dy) {
            error += dy;
            x0 += sx;
        }
        if (twice <= dx) {
            error += dx;
            y0 += sy;
        }
    }
}

void ZectrixGray4Canvas::DitherRect(int x, int y, int width, int height,
                                    uint8_t low, uint8_t high, int amount) {
    const int threshold = std::clamp(amount, 0, 16);
    const int left = std::max(0, x);
    const int top = std::max(0, y);
    const int right = std::min(kWidth, x + width);
    const int bottom = std::min(kHeight, y + height);
    for (int py = top; py < bottom; ++py) {
        for (int px = left; px < right; ++px) {
            const uint8_t level =
                kBayer4[py & 3][px & 3] < threshold ? high : low;
            Pixel(px, py, level);
        }
    }
}

void ZectrixGray4Canvas::Text(int x, int y, const char* text, int scale,
                              uint8_t level) {
    if (text == nullptr || scale <= 0) {
        return;
    }
    int cursor_x = x;
    for (const unsigned char* cursor =
             reinterpret_cast<const unsigned char*>(text);
         *cursor != '\0'; ++cursor) {
        unsigned char code = *cursor;
        if (code < 0x20 || code > 0x7e) {
            code = '?';
        }
        const size_t glyph_index = code - 0x20;
        const uint16_t* glyph = kZectrixAsciiFont8x16[glyph_index];
        const int glyph_width = kZectrixAsciiFontWidths[glyph_index];
        for (int row = 0; row < 16; ++row) {
            for (int column = 0; column < glyph_width; ++column) {
                if ((glyph[row] & (1U << (15 - column))) == 0) {
                    continue;
                }
                FillRect(cursor_x + column * scale, y + row * scale, scale,
                         scale, level);
            }
        }
        cursor_x += glyph_width * scale;
    }
}

void ZectrixGray4Canvas::TextCentered(int y, const char* text, int scale,
                                      uint8_t level) {
    Text((kWidth - TextWidth(text, scale)) / 2, y, text, scale, level);
}

int ZectrixGray4Canvas::TextWidth(const char* text, int scale) const {
    if (text == nullptr || scale <= 0) {
        return 0;
    }
    int width = 0;
    for (const unsigned char* cursor =
             reinterpret_cast<const unsigned char*>(text);
         *cursor != '\0'; ++cursor) {
        unsigned char code = *cursor;
        if (code < 0x20 || code > 0x7e) {
            code = '?';
        }
        width += kZectrixAsciiFontWidths[code - 0x20] * scale;
    }
    return width;
}
