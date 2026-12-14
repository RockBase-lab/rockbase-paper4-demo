#pragma once
#include "esp_err.h"
#include "gpio.h"
#include <cstddef>
#include <vector>
using spi_host_device_t=int;
using spi_device_handle_t=void*;
constexpr int SPI2_HOST=2, SPI_DMA_CH_AUTO=0, SPI_TRANS_USE_TXDATA=1;
struct spi_transaction_t { size_t length; int flags; unsigned char tx_data[4]; const void* tx_buffer; };
struct spi_bus_config_t { int mosi_io_num,miso_io_num,sclk_io_num,quadwp_io_num,quadhd_io_num,max_transfer_sz; };
struct spi_device_interface_config_t { int spics_io_num,clock_speed_hz,mode,queue_size; };
struct TestWrite { unsigned char command; std::vector<unsigned char> data; };
inline std::vector<TestWrite> test_writes;
inline int test_fail_after=-1;
inline int spi_device_polling_transmit(void*, spi_transaction_t* t) {
    if(test_fail_after==0) { test_fail_after=-1; return ESP_FAIL; }
    if(test_fail_after>0) --test_fail_after;
    const auto* p=t->flags & SPI_TRANS_USE_TXDATA ? t->tx_data : static_cast<const unsigned char*>(t->tx_buffer);
    if(!test_dc) test_writes.push_back({*p,{}});
    else if(!test_writes.empty()) test_writes.back().data.insert(test_writes.back().data.end(),p,p+t->length/8);
    return ESP_OK;
}
inline int spi_bus_initialize(int,const spi_bus_config_t*,int) { return ESP_OK; }
inline int spi_bus_add_device(int,const spi_device_interface_config_t*,void** h) { *h=reinterpret_cast<void*>(1); return ESP_OK; }
inline int spi_bus_remove_device(void*) { return ESP_OK; }
inline int spi_bus_free(int) { return ESP_OK; }
