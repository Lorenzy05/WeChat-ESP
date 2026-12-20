#ifndef BATTERY_METER_H
#define BATTERY_METER_H

#include <Arduino.h>

// INA3221 3-channel current/voltage monitor on the shared I2C bus.
//
//   begin() : probe 0x40..0x43, reset the chip, print the IDs
//   poll()  : read CH1/CH2/CH3 and print one comparison line per second
//
// The readings are kept so the UI can pick them up later; right now the
// module is a bring-up aid to find which channel the 4S pack is wired to.

namespace battery_meter {

void begin();
void poll();

// Refresh the pack channel (CH2) only, without the 1 s rate limit and without
// a serial line. Used during boot to watch the rail sag under the WiFi load.
void samplePack();

bool present();

// Latest readings, ch = 0..2 -> CH1..CH3. 0.0 when the chip is absent.
float channelVoltage(uint8_t ch);
float channelCurrent(uint8_t ch);

// Pack readings from BATTERY_PACK_CH (CH2): bus voltage and a rough
// 4S Li-ion state-of-charge estimate from the per-cell open-circuit curve.
float packVoltage();
uint8_t packPercent();

}  // namespace battery_meter

#endif  // BATTERY_METER_H
