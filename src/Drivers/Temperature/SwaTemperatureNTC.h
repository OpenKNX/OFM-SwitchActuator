#pragma once
#include "hardware.h"

// NTC thermistor on an ADC pin, voltage divider: series resistor to VCC, NTC to GND.
// The temperature is calculated with the beta equation and smoothed over several readings.
//
// hardware.h:
//   OPENKNX_SWA_NTC_PIN                 ADC pin
//   OPENKNX_SWA_NTC_SERIES_RESISTOR     series resistor in Ohm
//   OPENKNX_SWA_NTC_NOMINAL_RESISTANCE  resistance of the NTC at OPENKNX_SWA_NTC_NOMINAL_TEMP in Ohm
//   OPENKNX_SWA_NTC_NOMINAL_TEMP        nominal temperature in degree celsius (usually 25)
//   OPENKNX_SWA_NTC_BETA                beta value of the NTC
// optional:
//   OPENKNX_SWA_NTC_VCC_MV              supply voltage of the divider in mV (default 3300, ESP32 and ESP8266 only)
//   OPENKNX_SWA_NTC_INTERVAL            read interval in ms (default 1000)
//   OPENKNX_SWA_NTC_OFFSET              correction added to the result in K (default 0)
#ifdef OPENKNX_SWA_NTC_PIN
#include "SwaTemperatureSensor.h"

#ifndef OPENKNX_SWA_NTC_VCC_MV
  #define OPENKNX_SWA_NTC_VCC_MV 3300.0f
#endif
#ifndef OPENKNX_SWA_NTC_INTERVAL
  #define OPENKNX_SWA_NTC_INTERVAL 1000
#endif
#ifndef OPENKNX_SWA_NTC_OFFSET
  #define OPENKNX_SWA_NTC_OFFSET 0.0f
#endif

class SwaTemperatureNTC : public SwaTemperatureSensor
{
  public:
    void init() override;
    void loop() override;
    bool ready() const override { return _valid; }
    float temperature() const override { return _temperature; }
    const char *name() const override { return "NTC"; }

  private:
    // ratio of the measured voltage to the supply voltage (0..1)
    float readRatio();

    float _temperature = 0.0f;
    bool _valid = false;
    uint32_t _readTimer = 0;
    uint32_t _debugTimer = 0;
};
#endif
