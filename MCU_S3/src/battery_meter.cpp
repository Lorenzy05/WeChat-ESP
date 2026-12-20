#include "battery_meter.h"

#include <Wire.h>
#include <INA3221.h>

#include "config.h"

namespace {

INA3221 ina(INA3221_ADDR40_GND);

bool inaPresent = false;
float lastV[3] = {0.0f, 0.0f, 0.0f};
float lastI[3] = {0.0f, 0.0f, 0.0f};

uint32_t lastPoll = 0;
uint32_t lastWarn = 0;

const ina3221_ch_t CH[3] = {INA3221_CH1, INA3221_CH2, INA3221_CH3};

}  // namespace

void battery_meter::begin() {
    // The bus is already up: I2CDisplay::begin() ran Wire.begin(15, 16).
    // The library's begin() calls Wire.begin() again, which the ESP32 core
    // turns into a no-op once the master is started, so the pins stay.
    uint8_t addr = 0;
    for (uint8_t a = 0x40; a <= 0x43; ++a) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0) {
            addr = a;
            break;
        }
    }

    if (!addr) {
        Serial.println("[ina] INA3221 not found on 0x40..0x43 - "
                       "check SDA/SCL/VCC/GND and the A0 strap");
        return;
    }

    ina.setAddr(static_cast<ina3221_addr_t>(addr));
    ina.begin(&Wire);
    ina.reset();
    delay(2);
    ina.setShuntRes(INA3221_SHUNT_MOHM, INA3221_SHUNT_MOHM,
                    INA3221_SHUNT_MOHM);
    // The module really does have the 10 Ohm series filters ("100" marking),
    // so the compensated current is the accurate one here.
    ina.setFilterRes(INA3221_FILTER_OHM, INA3221_FILTER_OHM,
                     INA3221_FILTER_OHM);

    uint16_t manuf = ina.getManufID();
    uint16_t die = ina.getDieID();
    if (manuf != 0x5449 || die != 0x3220) {
        Serial.printf("[ina] unexpected IDs manuf=0x%04X die=0x%04X "
                      "(expect 0x5449 / 0x3220)\n",
                      manuf, die);
    }

    inaPresent = true;
    Serial.printf("[ina] INA3221 ready at 0x%02X, shunt %u mOhm, "
                  "filter %u Ohm\n",
                  addr, static_cast<unsigned>(INA3221_SHUNT_MOHM),
                  static_cast<unsigned>(INA3221_FILTER_OHM));
    Serial.println("[ina] CH1/CH2/CH3 report every second - "
                   "compare them to find the pack channel");
}

void battery_meter::poll() {
    uint32_t now = millis();
    if (now - lastPoll < BATTERY_REPORT_MS) return;
    lastPoll = now;

    if (!inaPresent) {
        if (lastWarn == 0 || now - lastWarn >= 30000UL) {
            lastWarn = now;
            Serial.println("[ina] not detected - battery report skipped");
        }
        return;
    }

    for (uint8_t c = 0; c < 3; ++c) {
        lastV[c] = ina.getVoltage(CH[c]);
        lastI[c] = ina.getCurrentCompensated(CH[c]);
    }

    char line[112];
    snprintf(line, sizeof(line),
             "[ina] CH1 %7.3fV %+7.3fA | CH2 %7.3fV %+7.3fA | "
             "CH3 %7.3fV %+7.3fA | pack %5.2fV %3u%%",
             lastV[0], lastI[0], lastV[1], lastI[1], lastV[2], lastI[2],
             packVoltage(), static_cast<unsigned>(packPercent()));
    Serial.println(line);
}

void battery_meter::samplePack() {
    if (!inaPresent) return;
    lastV[BATTERY_PACK_CH] = ina.getVoltage(CH[BATTERY_PACK_CH]);
    lastI[BATTERY_PACK_CH] =
        ina.getCurrentCompensated(CH[BATTERY_PACK_CH]);
}

bool battery_meter::present() {
    return inaPresent;
}

float battery_meter::channelVoltage(uint8_t ch) {
    return (ch < 3) ? lastV[ch] : 0.0f;
}

float battery_meter::channelCurrent(uint8_t ch) {
    return (ch < 3) ? lastI[ch] : 0.0f;
}

float battery_meter::packVoltage() {
    return lastV[BATTERY_PACK_CH];
}

uint8_t battery_meter::packPercent() {
    // Per-cell open-circuit voltage of a Li-ion 18650 (mV) vs state of
    // charge. The bus voltage is measured under load, so it sags a little
    // and the estimate is slightly conservative - good enough for an icon.
    static const uint16_t cellMvTable[] = {
        4200, 4150, 4100, 4050, 4000, 3960, 3920, 3890, 3860,
        3830, 3800, 3770, 3740, 3700, 3650, 3500, 3000};
    static const uint8_t percentTable[] = {
        100, 95, 90, 85, 80, 75, 70, 65, 60,
        55, 50, 40, 30, 20, 10, 5, 0};
    constexpr uint8_t N = sizeof(cellMvTable) / sizeof(cellMvTable[0]);

    float cellMv = packVoltage() * 1000.0f / BATTERY_CELLS;
    if (cellMv >= cellMvTable[0]) return 100;
    if (cellMv <= cellMvTable[N - 1]) return 0;

    for (uint8_t i = 0; i < N - 1; ++i) {
        // Table is descending: cellMvTable[i] > cellMv >= cellMvTable[i + 1].
        if (cellMv >= cellMvTable[i + 1]) {
            float span = static_cast<float>(cellMvTable[i] -
                                            cellMvTable[i + 1]);
            float t = (cellMv - cellMvTable[i + 1]) / span;
            float pct = percentTable[i + 1] +
                        t * (percentTable[i] - percentTable[i + 1]);
            return static_cast<uint8_t>(pct + 0.5f);
        }
    }
    return 0;
}
