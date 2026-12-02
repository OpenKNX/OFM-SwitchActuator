#include "SwaRelayDriver.h"

#ifdef ARDUINO_ARCH_ESP32
    #include "driver/gpio.h"
    #include "esp_attr.h"
    #include "esp_system.h"

// Pad hold over a deliberate restart. The hold latches the pad and survives a software reset (not a power-on); while it
// is set, the pin ignores every write. The levels are kept in RTC memory (not initialized at startup), a power-on
// starts with random content, therefore the magic and the reset reason are checked.
static constexpr uint32_t SWA_HOLD_MAGIC = 0x53574148; // "SWAH"
static constexpr uint32_t SWA_HOLD_TIMEOUT_MS = 10000; // hold without a restart: released after this time
RTC_NOINIT_ATTR static uint32_t s_holdMagic;
RTC_NOINIT_ATTR static uint64_t s_holdMask;  // pins held over the restart
RTC_NOINIT_ATTR static uint64_t s_holdLevel; // their levels

static bool holdStateValid()
{
    static int8_t valid = -1;
    if (valid < 0)
    {
        const esp_reset_reason_t reason = esp_reset_reason();
        valid = s_holdMagic == SWA_HOLD_MAGIC && reason != ESP_RST_POWERON && reason != ESP_RST_BROWNOUT;
        if (!valid)
        {
            s_holdMagic = 0;
            s_holdMask = 0;
            s_holdLevel = 0;
        }
    }
    return valid;
}

static bool holdPin(uint16_t pin)
{
    return pin < GPIO_NUM_MAX && pin < 64 && GPIO_IS_VALID_OUTPUT_GPIO(pin);
}
#endif

void SwaRelayDriver::releaseRemainingHolds()
{
#ifdef ARDUINO_ARCH_ESP32
    if (!holdStateValid())
        return;
    for (uint8_t pin = 0; pin < 64; pin++)
    {
        if (!((s_holdMask >> pin) & 1))
            continue;
        if (holdPin(pin))
            gpio_hold_dis((gpio_num_t)pin);
        logInfo("Relay", "GPIO %u: hold released (no relay driver)", pin);
    }
    s_holdMask = 0;
    s_holdMagic = 0;
#endif
}

// ------------------------------- monostable -------------------------------

SwaMonostableRelay::SwaMonostableRelay(uint16_t pin, uint8_t activeOn)
    : _pin(pin), _activeOn(activeOn)
{
}

void SwaMonostableRelay::init()
{
#ifdef ARDUINO_ARCH_ESP32
    // held over a deliberate restart: write the held level first, then release the hold, the relay does not drop out
    if (holdPin(_pin) && holdStateValid() && ((s_holdMask >> _pin) & 1))
    {
        _level = (s_holdLevel >> _pin) & 1;
        openknx.gpio.pinMode(_pin, OUTPUT, true, _level);
        openknx.gpio.digitalWrite(_pin, _level);
        gpio_hold_dis((gpio_num_t)_pin);
        s_holdMask &= ~(1ULL << _pin);
        _kept = true;
        logDebug("Relay", "GPIO %u: level %u kept over the restart", _pin, _level);
        return;
    }
#endif
    _level = !_activeOn;
    openknx.gpio.pinMode(_pin, OUTPUT, true, _level);
    // set it again the standard way, just in case
    openknx.gpio.digitalWrite(_pin, _level);
}

void SwaMonostableRelay::set(bool on)
{
    const uint8_t value = on ? _activeOn : !_activeOn;
    logDebug("Relay", "Write relay state %u to GPIO %u with value %u", on, _pin, value);
    _level = value;
    // while held (right before the restart) the pin ignores the write, the value applies when the hold is released
    openknx.gpio.digitalWrite(_pin, value);
}

void SwaMonostableRelay::loop()
{
#ifdef ARDUINO_ARCH_ESP32
    // held, but no restart followed: release, the last written level applies
    if (_held && delayCheck(_heldSince, SWA_HOLD_TIMEOUT_MS))
    {
        gpio_hold_dis((gpio_num_t)_pin);
        s_holdMask &= ~(1ULL << _pin);
        _held = false;
        logInfo("Relay", "GPIO %u: no restart, hold released", _pin);
    }
#endif
}

void SwaMonostableRelay::holdForRestart()
{
#ifdef ARDUINO_ARCH_ESP32
    if (!holdPin(_pin))
        return;
    if (s_holdMagic != SWA_HOLD_MAGIC)
    {
        s_holdMask = 0;
        s_holdLevel = 0;
        s_holdMagic = SWA_HOLD_MAGIC;
    }
    s_holdMask |= 1ULL << _pin;
    if (_level)
        s_holdLevel |= 1ULL << _pin;
    else
        s_holdLevel &= ~(1ULL << _pin);
    gpio_hold_en((gpio_num_t)_pin);
    _held = true;
    _heldSince = delayTimerInit();
    logDebug("Relay", "GPIO %u: level %u held for the restart", _pin, _level);
#endif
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
