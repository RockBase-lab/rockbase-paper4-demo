#ifndef ZECTRIX_BOARD_CONFIG_H_
#define ZECTRIX_BOARD_CONFIG_H_

#include "driver/gpio.h"
#include "sdkconfig.h"

// Board-specific pin map. Every value below is consumed by
// components/zectrix_board and by main/app_main.cc (EPD pins), so a new
// revision only has to be described here.
//
//   CONFIG_ZECTRIX_BOARD_NM_EPD_420_BW   - original two-key board (default)
//   CONFIG_ZECTRIX_BOARD_ROCKBASE_PAPER4 - RockBase Paper4 v1.1, three keys
//
// The paper4 map follows src/config.h of gitee.com/Rockbase-iot/RockBase-Paper4.

#if defined(CONFIG_ZECTRIX_BOARD_ROCKBASE_PAPER4)

#define ZECTRIX_BOARD_NAME "ROCKBASE PAPER4"

#define ZECTRIX_AUDIO_SAMPLE_RATE 16000
#define ZECTRIX_AUDIO_MCLK GPIO_NUM_21
#define ZECTRIX_AUDIO_WS GPIO_NUM_17
#define ZECTRIX_AUDIO_BCLK GPIO_NUM_15
#define ZECTRIX_AUDIO_DIN GPIO_NUM_16
#define ZECTRIX_AUDIO_DOUT GPIO_NUM_18
// v1.1: the ES8311 codec and the external class-D PA share ONE enable net.
// GPIO44 is the WS2812 data line on this board and must never be driven as
// a rail enable, so the audio rail moves from GPIO44 to GPIO41.
#define ZECTRIX_AUDIO_PA GPIO_NUM_41
#define ZECTRIX_AUDIO_POWER GPIO_NUM_41

#define ZECTRIX_I2C_SDA GPIO_NUM_39
#define ZECTRIX_I2C_SCL GPIO_NUM_38

// UP / DOWN / AI. The key labelled "AI" on the panel is the BOOT key.
// All three are active low with external pull-ups.
#define ZECTRIX_BUTTON_OK GPIO_NUM_0  // AI / BOOT
#define ZECTRIX_BUTTON_UP GPIO_NUM_45
#define ZECTRIX_BUTTON_DOWN GPIO_NUM_48

#define CHARGE_DETECT_GPIO GPIO_NUM_NC
#define CHARGE_FULL_GPIO GPIO_NUM_NC
#define CHARGE_DETECT_CHARGING_LEVEL 0

#define ZECTRIX_POWER_LED GPIO_NUM_NC
#define ZECTRIX_BATTERY_ADC GPIO_NUM_3
// GPIO40 switches five rails at once: battery divider (Q10), AHT20 and the
// I2C pull-ups (Q2), SD + NFC (Q11) and the WS2812 boost (Q14). The pull-ups
// are the reason it has to stay HIGH for the whole session - pulsing it low
// between battery reads would drop the I2C bus.
#define ZECTRIX_ADC_POWER GPIO_NUM_40
#define ZECTRIX_ADC_POWER_ALWAYS_ON 1

// EPD on the dedicated FSPI (SPI2) bus, write only (panel MISO is NC).
// v1.1 moved RST from GPIO5 to GPIO43, which is also U0TXD: any UART0 console
// traffic resets the panel, so the console must be USB Serial/JTAG. The
// CMake guard in cmake/zectrix_board_switch.cmake enforces that.
#define ZECTRIX_EPD_PIN_SCLK GPIO_NUM_2
#define ZECTRIX_EPD_PIN_MOSI GPIO_NUM_1
#define ZECTRIX_EPD_PIN_CS GPIO_NUM_46
#define ZECTRIX_EPD_PIN_DC GPIO_NUM_4
#define ZECTRIX_EPD_PIN_RST GPIO_NUM_43
#define ZECTRIX_EPD_PIN_BUSY GPIO_NUM_6

// PCF8563 INT. v1.1 moved it from GPIO43 to GPIO5 so it sits in VDD3P3_RTC
// and can wake a deep sleep (only GPIO0-21 can). Open drain, 10k pull-up to
// the always-on 3V3 rail.
#define ZECTRIX_RTC_INT_GPIO GPIO_NUM_5
#define ZECTRIX_RTC_INT_CAN_WAKE 1

#else  // CONFIG_ZECTRIX_BOARD_NM_EPD_420_BW

#define ZECTRIX_BOARD_NAME "NM-EPD-420-BW"

#define ZECTRIX_AUDIO_SAMPLE_RATE 16000
#define ZECTRIX_AUDIO_MCLK GPIO_NUM_21
#define ZECTRIX_AUDIO_WS GPIO_NUM_17
#define ZECTRIX_AUDIO_BCLK GPIO_NUM_15
#define ZECTRIX_AUDIO_DIN GPIO_NUM_16
#define ZECTRIX_AUDIO_DOUT GPIO_NUM_18
#define ZECTRIX_AUDIO_PA GPIO_NUM_41
#define ZECTRIX_AUDIO_POWER GPIO_NUM_44

#define ZECTRIX_I2C_SDA GPIO_NUM_39
#define ZECTRIX_I2C_SCL GPIO_NUM_38

#define ZECTRIX_BUTTON_OK GPIO_NUM_0
#define ZECTRIX_BUTTON_UP GPIO_NUM_NC
#define ZECTRIX_BUTTON_DOWN GPIO_NUM_45

#define CHARGE_DETECT_GPIO GPIO_NUM_NC
#define CHARGE_FULL_GPIO GPIO_NUM_NC
#define CHARGE_DETECT_CHARGING_LEVEL 0

#define ZECTRIX_POWER_LED GPIO_NUM_NC
#define ZECTRIX_BATTERY_ADC GPIO_NUM_3
#define ZECTRIX_ADC_POWER GPIO_NUM_43
// This board has a dedicated ADC enable, so the battery divider is only
// powered while a reading is taken.
#define ZECTRIX_ADC_POWER_ALWAYS_ON 0

#define ZECTRIX_EPD_PIN_SCLK GPIO_NUM_2
#define ZECTRIX_EPD_PIN_MOSI GPIO_NUM_1
#define ZECTRIX_EPD_PIN_CS GPIO_NUM_46
#define ZECTRIX_EPD_PIN_DC GPIO_NUM_4
#define ZECTRIX_EPD_PIN_RST GPIO_NUM_5
#define ZECTRIX_EPD_PIN_BUSY GPIO_NUM_6

// No RTC on this board, so BOOT (GPIO0) is the only deep-sleep wake pad.
#define ZECTRIX_RTC_INT_GPIO GPIO_NUM_NC
#define ZECTRIX_RTC_INT_CAN_WAKE 0

#endif  // CONFIG_ZECTRIX_BOARD_ROCKBASE_PAPER4

#endif  // ZECTRIX_BOARD_CONFIG_H_
