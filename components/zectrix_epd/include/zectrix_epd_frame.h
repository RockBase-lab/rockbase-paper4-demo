#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

// Internal 1bpp helpers. Width/x/window width are byte aligned; callers validate
// bounds and buffer sizes. White=1, MSB is the left pixel, no row padding.
namespace zectrix_epd_frame {
struct Delta {
    int x = 0, y = 0, width = 0, height = 0;
    uint32_t changed_pixels = 0, white_to_black = 0, black_to_white = 0;
};

inline void MergeWindow(uint8_t* frame, int frame_width, int x, int y,
                        int width, int height, const uint8_t* packed) {
    const size_t stride = frame_width / 8, row_bytes = width / 8;
    for (int row = 0; row < height; ++row) {
        std::memcpy(frame + (y + row) * stride + x / 8,
                    packed + row * row_bytes, row_bytes);
    }
}

inline void CopyWindow(const uint8_t* frame, int frame_width, const Delta& d,
                       uint8_t* packed) {
    const size_t stride = frame_width / 8, row_bytes = d.width / 8;
    for (int row = 0; row < d.height; ++row) {
        std::memcpy(packed + row * row_bytes,
                    frame + (d.y + row) * stride + d.x / 8, row_bytes);
    }
}

inline Delta FindDelta(const uint8_t* old, const uint8_t* next, int width, int height) {
    Delta d;
    const int stride = width / 8;
    int left = stride, right = -1, top = height, bottom = -1;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < stride; ++x) {
            const size_t i = static_cast<size_t>(y) * stride + x;
            if (old[i] == next[i]) continue;
            if (x < left) left = x;
            if (x > right) right = x;
            if (y < top) top = y;
            bottom = y;
            d.white_to_black += __builtin_popcount(static_cast<unsigned>(old[i] & ~next[i]));
            d.black_to_white += __builtin_popcount(static_cast<unsigned>(~old[i] & next[i]));
        }
    }
    d.changed_pixels = d.white_to_black + d.black_to_white;
    if (right >= left) {
        d.x = left * 8; d.y = top;
        d.width = (right - left + 1) * 8; d.height = bottom - top + 1;
    }
    return d;
}
}  // namespace zectrix_epd_frame
