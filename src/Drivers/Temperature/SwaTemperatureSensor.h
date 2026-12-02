#pragma once
#include "OpenKNX.h"

// Temperature sensor abstraction of the switch actuator (device temperature, e.g. for an
// overtemperature shutdown). The module only reads the temperature, the driver handles the
// sensor. The driver is selected per hardware in SwaDrivers.cpp (see createTemperatureSensor()).
//
// Available drivers:
//   SwaTemperatureNTC - NTC thermistor on an ADC pin
//                       (hardware.h: OPENKNX_SWA_NTC_PIN, see SwaTemperatureNTC.h)

class SwaTemperatureSensor
{
  public:
    virtual ~SwaTemperatureSensor() {}

    // prepare the hardware, called once on startup
    virtual void init() = 0;

    // called in every loop of the module
    virtual void loop() = 0;

    // true as long as the sensor delivers valid values
    virtual bool ready() const = 0;

    // temperature in degree celsius, only valid if ready()
    virtual float temperature() const = 0;

    virtual const char *name() const = 0;
};
