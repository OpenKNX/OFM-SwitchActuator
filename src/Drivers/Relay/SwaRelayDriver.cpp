#include "SwaRelayDriver.h"

// ------------------------------- monostable -------------------------------

SwaMonostableRelay::SwaMonostableRelay(uint16_t pin, uint8_t activeOn)
    : _pin(pin), _activeOn(activeOn)
{
}

void SwaMonostableRelay::init()
{
    openknx.gpio.pinMode(_pin, OUTPUT, true, !_activeOn);
    // set it again the standard way, just in case
    openknx.gpio.digitalWrite(_pin, !_activeOn);
}

void SwaMonostableRelay::set(bool on)
{
    const uint8_t value = on ? _activeOn : !_activeOn;
    logDebug("Relay", "Write relay state %u to GPIO %u with value %u", on, _pin, value);
    openknx.gpio.digitalWrite(_pin, value);
}

// ------------------------------- bistable -------------------------------

SwaBistableRelay::SwaBistableRelay(uint16_t setPin, uint16_t resetPin, uint8_t setActiveOn, uint8_t resetActiveOn, uint16_t impulseLengthMs)
    : _setPin(setPin), _resetPin(resetPin), _setActiveOn(setActiveOn), _resetActiveOn(resetActiveOn), _impulseLengthMs(impulseLengthMs)
{
}

void SwaBistableRelay::init()
{
    openknx.gpio.pinMode(_setPin, OUTPUT, true, !_setActiveOn);
    openknx.gpio.pinMode(_resetPin, OUTPUT, true, !_resetActiveOn);
    // set it again the standard way, just in case
    release();
}

void SwaBistableRelay::release()
{
    openknx.gpio.digitalWrite(_setPin, !_setActiveOn);
    openknx.gpio.digitalWrite(_resetPin, !_resetActiveOn);
}

void SwaBistableRelay::set(bool on)
{
    // ensure both coils are off first
    release();

    const uint16_t pin = on ? _setPin : _resetPin;
    const uint8_t activeOn = on ? _setActiveOn : _resetActiveOn;
    logDebug("Relay", "Write relay state %u to GPIO %u with value %u", on, pin, activeOn);
    openknx.gpio.digitalWrite(pin, activeOn);

    _impulseTimer = delayTimerInit();
}

void SwaBistableRelay::loop()
{
    if (_impulseTimer > 0 && delayCheck(_impulseTimer, _impulseLengthMs))
    {
        release();
        _impulseTimer = 0;
    }
}

void SwaBistableRelay::setBlocking(bool on)
{
    set(on);
    delay(_impulseLengthMs);
    release();
    _impulseTimer = 0;
}
