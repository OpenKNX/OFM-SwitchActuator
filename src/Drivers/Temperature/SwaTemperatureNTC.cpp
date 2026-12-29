#include "SwaTemperatureNTC.h"

#ifdef OPENKNX_SWA_NTC_PIN

#define NTC_KELVIN 273.15f
#define NTC_FILTER 0.25f      // weight of a new reading (exponential smoothing)
#define NTC_RATIO_MIN 0.005f  // below: NTC shorted
#define NTC_RATIO_MAX 0.995f  // above: NTC open / not connected

void SwaTemperatureNTC::init()
{
#ifdef ARDUINO_ARCH_RP2040
    analogReadResolution(12);
#endif
    pinMode(OPENKNX_SWA_NTC_PIN, INPUT);
}

float SwaTemperatureNTC::readRatio()
{
#if defined(ARDUINO_ARCH_ESP32)
    // calibrated reading, default attenuation covers up to ~3.1 V
    return analogReadMilliVolts(OPENKNX_SWA_NTC_PIN) / OPENKNX_SWA_NTC_VCC_MV;
#elif defined(ARDUINO_ARCH_ESP8266)
    // 10 bit, full scale 1.0 V. Below about 16 °C (32k/10k) the ADC is saturated, colder is not shown
    return analogRead(OPENKNX_SWA_NTC_PIN) * 1000.0f / 1023.0f / OPENKNX_SWA_NTC_VCC_MV;
#else
    return analogRead(OPENKNX_SWA_NTC_PIN) / 4095.0f;
#endif
}

void SwaTemperatureNTC::loop()
{
    if (_readTimer > 0 && !delayCheck(_readTimer, OPENKNX_SWA_NTC_INTERVAL))
        return;

    _readTimer = delayTimerInit();

    const float ratio = readRatio();
    if (ratio < NTC_RATIO_MIN || ratio > NTC_RATIO_MAX)
    {
        if (_valid)
            logError("NTC", "Invalid reading (ratio %.3f), sensor shorted or open", ratio);
        _valid = false;
        return;
    }

    // divider: series resistor to VCC, NTC to GND -> R_ntc = R_series * U / (VCC - U)
    const float resistance = OPENKNX_SWA_NTC_SERIES_RESISTOR * ratio / (1.0f - ratio);

    // beta equation: 1/T = 1/T0 + ln(R/R0)/B
    const float invT = 1.0f / (OPENKNX_SWA_NTC_NOMINAL_TEMP + NTC_KELVIN) +
                       logf(resistance / OPENKNX_SWA_NTC_NOMINAL_RESISTANCE) / OPENKNX_SWA_NTC_BETA;
    const float temperature = 1.0f / invT - NTC_KELVIN + OPENKNX_SWA_NTC_OFFSET;

    if (!_valid)
        _temperature = temperature;
    else
        _temperature += (temperature - _temperature) * NTC_FILTER;
    _valid = true;

    if (delayCheck(_debugTimer, 10000))
    {
        logTrace("NTC", "R: %.0f Ohm, T: %.1f C", resistance, _temperature);
        _debugTimer = delayTimerInit();
    }
}
#endif
