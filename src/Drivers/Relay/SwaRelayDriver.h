#pragma once
#include "OpenKNX.h"

// Relay driver abstraction of the switch actuator.
//
// A channel only knows "relay on/off" and delegates the hardware specific part to a driver.
// The driver is selected per hardware in SwaDrivers.cpp (see createRelayDriver()).
//
// Available drivers:
//   SwaMonostableRelay - one pin, active as long as the relay is switched on
//                        (hardware.h: OPENKNX_SWA_MONOSTABLE + OPENKNX_SWA_SET_PINS)
//   SwaBistableRelay   - latching relay with set and reset coil, driven by a short impulse
//                        (hardware.h: OPENKNX_SWA_SET_PINS + OPENKNX_SWA_RESET_PINS)
class SwaRelayDriver
{
  public:
    virtual ~SwaRelayDriver() {}

    // bring the hardware into a safe state (no coil energized), called once on startup
    virtual void init() = 0;

    // switch the relay contact (non-blocking)
    virtual void set(bool on) = 0;

    // called in every loop, e.g. to end a coil impulse
    virtual void loop() {}

    // Relay hold over a deliberate restart (ESP32 pad hold, like the Shelly firmware): holdForRestart() latches the
    // output level right before the restart. init() after the restart takes the latched level over without a gap (the
    // relay does not drop out) and releases the hold. kept() tells whether init() kept a level, the channel then has to
    // set the output itself (restore from the flash or the safe state). A hold that is not followed by a restart is
    // released by loop() after a few seconds. Default: no hold (the relay drops out during the restart).
    virtual void holdForRestart() {}
    virtual bool kept() const { return false; }
    // releases holds of pins whose driver was not created after the restart (other hardware/configuration)
    static void releaseRemainingHolds();

    // switch the relay contact and wait until switching is finished (used by test mode)
    virtual void setBlocking(bool on) { set(on); }

    virtual const char *name() const = 0;
};

class SwaMonostableRelay : public SwaRelayDriver
{
  public:
    SwaMonostableRelay(uint16_t pin, uint8_t activeOn);

    void init() override;
    void set(bool on) override;
    void loop() override;
    void holdForRestart() override;
    bool kept() const override { return _kept; }
    const char *name() const override { return "monostable"; }

  private:
    uint16_t _pin;
    uint8_t _activeOn;
    uint8_t _level = 0;        // last level written to the pin
    bool _kept = false;        // init() took the level held over the restart over
    bool _held = false;        // holdForRestart() latched the pin
    uint32_t _heldSince = 0;
};

class SwaBistableRelay : public SwaRelayDriver
{
  public:
    SwaBistableRelay(uint16_t setPin, uint16_t resetPin, uint8_t setActiveOn, uint8_t resetActiveOn, uint16_t impulseLengthMs);

    void init() override;
    void set(bool on) override;
    void loop() override;
    void setBlocking(bool on) override;
    const char *name() const override { return "bistable"; }

  private:
    void release();

    uint16_t _setPin;
    uint16_t _resetPin;
    uint8_t _setActiveOn;
    uint8_t _resetActiveOn;
    uint16_t _impulseLengthMs;
    uint32_t _impulseTimer = 0;
};
