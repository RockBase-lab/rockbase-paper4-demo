// Exercise the actual driver using a recorded SPI transport; no optical claims.
#include "../components/zectrix_epd/zectrix_epd.cc"
#include <cassert>
#include <cstdio>
#include <vector>

std::vector<int> Masks() {
    std::vector<int> out;
    for (auto& w : test_writes) if (w.command == 0x22 && !w.data.empty()) out.push_back(w.data[0]);
    return out;
}
const std::vector<unsigned char>& Bank(int cmd) {
    for (auto& w : test_writes) if (w.command == cmd) return w.data;
    assert(false); static std::vector<unsigned char> empty; return empty;
}
int main() {
    zectrix_epd_config_t config;
    zectrix_epd_get_config(ZECTRIX_EPD_CONTROLLER_UC8176, &config);
    zectrix_epd_handle_t h=nullptr;
    assert(zectrix_epd_new(&config,&h)==ESP_OK);
    assert(zectrix_epd_power_on(h)==ESP_OK);
    std::vector<uint8_t> frame(15000,0xff);
    assert(zectrix_epd_refresh_full_1bpp(h,frame.data(),frame.size())==ESP_OK);
    zectrix_epd_rect_t r{8,20,16,2};
    uint8_t patch[]{0x00,0x01,0x02,0x03};
    test_writes.clear();
    assert(zectrix_epd_refresh_partial_1bpp(h,&r,patch,4)==ESP_OK);
    assert((Masks()==std::vector<int>{0xc0,0xff}));
    assert(Bank(0x24).size()==15000 && Bank(0x26).size()==15000);
    assert(h->shadow[20*50+1]==0 && h->shadow[21*50+2]==3);
    for (auto profile : {ZECTRIX_EPD_PARTIAL_STREAM, ZECTRIX_EPD_PARTIAL_WINDOW}) {
        assert(zectrix_epd_set_partial_profile(h,profile)==ESP_OK);
        test_writes.clear();
        assert(zectrix_epd_refresh_partial_1bpp(h,&r,patch,4)==ESP_OK);
        assert((Masks()==std::vector<int>{0xc0,0xfc}));
        assert(Bank(0x24).size()==(profile==ZECTRIX_EPD_PARTIAL_WINDOW?4:15000));
        assert(Bank(0x26).size()==Bank(0x24).size());
        test_writes.clear();
        const std::vector<uint8_t> previous(h->shadow, h->shadow + 15000);
        const std::vector<uint8_t> old_patch(patch, patch + 4);
        patch[0]^=0xff;
        assert(zectrix_epd_refresh_partial_1bpp(h,&r,patch,4)==ESP_OK);
        assert((Masks()==std::vector<int>{0xfc}));
        if (profile == ZECTRIX_EPD_PARTIAL_WINDOW) {
            assert(Bank(0x26) == old_patch);
            assert(Bank(0x24) == std::vector<uint8_t>(patch, patch + 4));
        } else {
            assert(Bank(0x26) == previous);
            assert(Bank(0x24) == std::vector<uint8_t>(h->shadow, h->shadow + 15000));
        }
        for (size_t i = 0; i < previous.size(); ++i) {
            if (i < 20*50+1 || i > 21*50+2 || (i > 20*50+2 && i < 21*50+1))
                assert(h->shadow[i] == previous[i]);
        }
        zectrix_epd_refresh_stats_t stats;
        assert(zectrix_epd_get_refresh_stats(h,&stats)==ESP_OK);
        assert(!stats.full && stats.total_us>0 && stats.waveform_us>0);
        assert(stats.ram_bytes==(profile==ZECTRIX_EPD_PARTIAL_WINDOW?8:30000));
        assert(zectrix_epd_refresh_full_1bpp(h,frame.data(),frame.size())==ESP_OK);
        test_writes.clear();
        assert(zectrix_epd_refresh_partial_1bpp(h,&r,patch,4)==ESP_OK);
        assert((Masks()==std::vector<int>{0xc0,0xfc}));
    }
    // Maintenance must display this request, not return after refreshing stale shadow.
    assert(zectrix_epd_set_partial_refresh_limit(h,1)==ESP_OK);
    test_writes.clear();
    patch[0]=0x55;
    assert(zectrix_epd_refresh_partial_1bpp(h,&r,patch,4)==ESP_OK);
    assert(Bank(0x24).size()==15000 && Bank(0x24)[20*50+1]==0x55);
    assert(h->shadow[20*50+1]==0x55 && h->partial_since_full==0);
    // Failed transfers and BUSY timeouts forbid further partials until full recovery.
    test_fail_after=5;
    assert(zectrix_epd_refresh_partial_1bpp(h,&r,patch,4)==ESP_FAIL);
    assert(!h->shadow_valid);
    assert(zectrix_epd_refresh_partial_1bpp(h,&r,patch,4)==ESP_ERR_INVALID_STATE);
    assert(zectrix_epd_refresh_full_1bpp(h,frame.data(),frame.size())==ESP_OK);
    test_busy=true;
    assert(zectrix_epd_refresh_partial_1bpp(h,&r,patch,4)==ESP_ERR_TIMEOUT);
    test_busy=false;
    assert(!h->shadow_valid);
    assert(zectrix_epd_refresh_full_1bpp(h,frame.data(),frame.size())==ESP_OK);
    assert(zectrix_epd_power_off(h)==ESP_OK);
    assert(zectrix_epd_set_partial_profile(h,ZECTRIX_EPD_PARTIAL_BASELINE)==ESP_OK);
    assert(zectrix_epd_power_on(h)==ESP_OK);
    assert(zectrix_epd_refresh_partial_1bpp(h,&r,patch,4)==ESP_ERR_INVALID_STATE);
    assert(zectrix_epd_set_partial_profile(h,static_cast<zectrix_epd_partial_profile_t>(99))==ESP_ERR_INVALID_ARG);
    assert(zectrix_epd_del(h)==ESP_OK);
    puts("driver tests passed; baseline/stream/window, cadence, transport failure, timeout and reset");
}
