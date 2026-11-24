#include "zectrix_epd_frame.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>

int main() {
    using namespace zectrix_epd_frame;
    std::vector<uint8_t> old(15000, 0xff), next = old, packed(15000);
    auto d = FindDelta(old.data(), next.data(), 400, 300);
    assert(d.changed_pixels == 0 && d.width == 0 && d.height == 0);
    next[14999] = 0xfe;
    d = FindDelta(old.data(), next.data(), 400, 300);
    assert(d.x == 392 && d.y == 299 && d.width == 8 && d.height == 1);
    assert(d.changed_pixels == 1 && d.white_to_black == 1 && d.black_to_white == 0);
    CopyWindow(next.data(), 400, d, packed.data());
    MergeWindow(old.data(), 400, d.x, d.y, d.width, d.height, packed.data());
    assert(old == next);
    next[0] ^= 0x80;
    d = FindDelta(old.data(), next.data(), 400, 300);
    assert(d.x == 0 && d.y == 0 && d.width == 8 && d.height == 1);
    std::mt19937 rng(420);
    for (int trial = 0; trial < 200; ++trial) {
        next = old;
        const int x = rng() % 400, y = rng() % 300;
        next[y * 50 + x / 8] ^= 0x80 >> (x % 8);
        for (int i = 0; i < trial; ++i) next[rng() % 15000] ^= rng() & 255;
        d = FindDelta(old.data(), next.data(), 400, 300);
        assert(d.x % 8 == 0 && d.width % 8 == 0 && d.x + d.width <= 400);
        unsigned flips = 0;
        for (size_t i = 0; i < old.size(); ++i)
            flips += __builtin_popcount(static_cast<unsigned>(old[i] ^ next[i]));
        assert(d.changed_pixels == flips);
        assert(d.white_to_black + d.black_to_white == flips);
        CopyWindow(next.data(), 400, d, packed.data());
        MergeWindow(old.data(), 400, d.x, d.y, d.width, d.height, packed.data());
        assert(old == next);
    }
    // Replay the exact embedded video through packed changed rectangles.
    FILE* f = fopen("main/assets/rockbase_demo.bin", "rb");
    assert(f);
    unsigned char header[12]; assert(fread(header, 1, 12, f) == 12);
    const int frames = header[8] | header[9] << 8;
    unsigned long bytes = 0;
    for (int i = 0; i < frames; ++i) {
        unsigned char duration[2]; assert(fread(duration, 1, 2, f) == 2);
        assert(fread(next.data(), 1, 15000, f) == 15000);
        if (i == 0) { old = next; continue; }
        d = FindDelta(old.data(), next.data(), 400, 300);
        CopyWindow(next.data(), 400, d, packed.data());
        MergeWindow(old.data(), 400, d.x, d.y, d.width, d.height, packed.data());
        bytes += d.width / 8 * d.height;
        assert(old == next);
    }
    fclose(f);
    printf("frame tests passed; %d frames reconstructed, window payload %lu vs %d bytes\n",
           frames, bytes, (frames - 1) * 15000);
}
