#pragma once
#include "hardware.h"
#include "Relay/SwaRelayDriver.h"
#include "Temperature/SwaTemperatureSensor.h"

// Creates the hardware drivers of a channel, selected by the defines in hardware.h.
//
// Relay driver:
//   OPENKNX_SWA_MONOSTABLE defined  -> SwaMonostableRelay (OPENKNX_SWA_SET_PINS)
//   otherwise                       -> SwaBistableRelay   (OPENKNX_SWA_SET_PINS, OPENKNX_SWA_RESET_PINS)
//
// The power measurement (power meter drivers, current, load monitoring) is in the module OFM-PowerSensor, the switch
// actuator reads the motor current of a roller shutter from a KO (SwitchActuatorShutter.cpp).
//
// Temperature sensor of the device (optional, one per module, nullptr if the hardware has none):
//   OPENKNX_SWA_NTC_PIN defined         -> SwaTemperatureNTC
//
// To support new hardware, implement SwaRelayDriver or SwaTemperatureSensor and add it here.
namespace SwaDrivers
{
    SwaRelayDriver *createRelayDriver(uint8_t channelIndex);
    SwaTemperatureSensor *createTemperatureSensor();
} // namespace SwaDrivers

#if defined(OPENKNX_SWA_NTC_PIN)
  #define OPENKNX_SWA_TEMPERATURE_SENSOR
#endif
