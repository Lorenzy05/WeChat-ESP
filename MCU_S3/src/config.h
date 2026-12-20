#ifndef CONFIG_H
#define CONFIG_H

// ---------------------------------------------------------------------------
// Shared pin map for the 暖家 terminal
//
//   SPI TFT (ILI9341) : MISO 12, MOSI 11, SCLK 13, CS 10, DC 9, RST 8
//   Buttons           : 1, 2, 4, 5      (see button.h)
//   IR receiver       : 14             (see Test_IRremote_Control.cpp)
//   Buzzer            : 17             (+ pin, - to GND; see BUZZER_PIN below)
//   I2C bus           : SDA 15, SCL 16 (SSD1306 OLED + INA3221 battery monitor)
//
// Pins 19/20 are USB, 43/44 are UART0, 26-37 are used by the N16R8 PSRAM/flash,
// 0/3/45/46 are strapping pins - all avoided on purpose.
// ---------------------------------------------------------------------------

#define I2C_SDA_PIN   15
#define I2C_SCL_PIN   16
#define I2C_CLOCK_HZ  100000UL   // PCF8574 (1602 backpack) is 100 kHz rated

#define IR_RX_PIN     14

// INA3221 battery monitor on the same I2C bus as the OLED.
// Address: A0 strap selects 0x40..0x43; battery_meter::begin() probes all
// four, so the module strap doesn't have to match anything here.
// Module markings: shunt 2512 = "R100" (0.1 Ohm), series filters = "100"
// (10 Ohm). Full scale with a 0.1 Ohm shunt is about +/-1.6 A per channel.
#define INA3221_SHUNT_MOHM   100
#define INA3221_FILTER_OHM   10
#define BATTERY_REPORT_MS    1000UL

// 4S 18650 pack on CH2. Channel indexes: CH1=0, CH2=1, CH3=2.
#define BATTERY_CELLS        4
#define BATTERY_PACK_CH      1

// Buzzer: + to BUZZER_PIN, - to GND.
// Active and passive buzzers both work (tone() drives a 2.7 kHz PWM).
#define BUZZER_PIN    17

// ---------------------------------------------------------------------------
// Boot power budget
//
// 4S 18650 -> 5 V buck -> 5Vin. At low charge the pack sag plus the buck's
// load-step response cannot always cover the boot-time current peak (TFT
// init burst + flash access + WiFi radio calibration). To keep the boot
// inside the 5 V/3.3 V rail's capability:
//   - stay at 80 MHz until the UI is up (240 MHz adds tens of mA),
//   - settle the rail after the TFT/filesystem bring-up,
//   - cap the blocking WiFi connect window and finish the UI regardless,
//   - defer NTP until the association burst is over.
// Worst-case boot stays under ~9 s; 10 s is acceptable for this device.
// ---------------------------------------------------------------------------
#define BOOT_CPU_MHZ          80
#define BOOT_SETTLE_MS        1500UL
#define BOOT_WIFI_WINDOW_MS   5000UL
#define BOOT_NTP_DELAY_MS     5000UL
#define BOOT_TX_BOOST_MS      20000UL   // link stable -> back to 11 dBm
#define BOOT_TX_FALLBACK_MS   30000UL   // still no link -> 11 dBm for range

#endif  // CONFIG_H
