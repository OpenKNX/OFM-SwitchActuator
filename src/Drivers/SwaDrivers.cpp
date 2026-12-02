#include "hardware.h"
#include "SwaDrivers.h"
#include "Temperature/SwaTemperatureNTC.h"

#if OPENKNX_SWA_CHANNEL_COUNT > 0
static const uint16_t SWA_SET_PINS[OPENKNX_SWA_CHANNEL_COUNT] = {OPENKNX_SWA_SET_PINS};
  #ifndef OPENKNX_SWA_MONOSTABLE
static const uint16_t SWA_RESET_PINS[OPENKNX_SWA_CHANNEL_COUNT] = {OPENKNX_SWA_RESET_PINS};
  #endif
#endif

namespace SwaDrivers
{
    SwaRelayDriver *createRelayDriver(uint8_t channelIndex)
    {
#if OPENKNX_SWA_CHANNEL_COUNT > 0
        if (channelIndex >= OPENKNX_SWA_CHANNEL_COUNT)
            return nullptr;

  #ifdef OPENKNX_SWA_MONOSTABLE
        return new SwaMonostableRelay(SWA_SET_PINS[channelIndex], OPENKNX_SWA_SET_ACTIVE_ON);
  #else
        return new SwaBistableRelay(SWA_SET_PINS[channelIndex], SWA_RESET_PINS[channelIndex],
                                    OPENKNX_SWA_SET_ACTIVE_ON, OPENKNX_SWA_RESET_ACTIVE_ON,
                                    OPENKNX_SWA_BISTABLE_IMPULSE_LENGTH);
  #endif
#else
        return nullptr;
#endif
    }

    SwaTemperatureSensor *createTemperatureSensor()
    {
#if defined(OPENKNX_SWA_NTC_PIN)
        return new SwaTemperatureNTC();
#else
        return nullptr;
#endif
    }
} // namespace SwaDrivers
