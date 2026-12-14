#pragma once
#include "OpenKNX.h"
#include "SwitchActuatorChannel.h"
#include "hardware.h"
#include "knxprod.h"

// flash content: version, magic word, channel count, relay states (1 bit per channel) (version 0, published in devel),
// since version 1 additionally per channel: roller shutter position and
// slat position (1 byte each, 0-200 = 0-100 %, 255 unknown), measured travel times up and down (4 bytes each, ms, 0 = none).
// Version 1 starts with a flags byte (after the relay states): OPENKNX_SWA_FLASH_FLAG_CLEAN = saved right before a
// deliberate restart, only then the roller shutter positions are restored, and without a detection of the voltage loss
// (no SAVE_INTERRUPT_PIN, e.g. KNX IP devices) also the relay states. The module does not save on its own,
// OGM-Common does ("Zyklisches speichern", manual save, before a restart and before the tables are unloaded).
#define OPENKNX_SWA_FLASH_VERSION 1
#define OPENKNX_SWA_FLASH_MAGIC_WORD 3441922009
#define OPENKNX_SWA_FLASH_FLAG_CLEAN 0x01
#define OPENKNX_LEDFUNC_SWA_STATUS 800
#define OPENKNX_LEDFUNC_SWA_CHANNEL_STATUS (OPENKNX_LEDFUNC_SWA_STATUS + _channelIndex + 1)

// Relay and temperature sensor hardware is handled by drivers, see SwaDrivers.h. The power measurement is a module of
// its own (OFM-PowerSensor), the roller shutter reads the motor current from a KO (no C++ interface). Operating hours
// counters are in OFM-Meter.
// OPENKNX_SWA_MONOSTABLE: relays are driven by a single, permanently active pin
// (OPENKNX_SWA_SET_PINS). OPENKNX_SWA_RESET_PINS, OPENKNX_SWA_RESET_ACTIVE_ON and
// OPENKNX_SWA_BISTABLE_IMPULSE_LENGTH are not needed then.

#ifdef OPENKNX_SWA_STATUS_PINS
const uint16_t RELAY_STATUS_PINS[OPENKNX_SWA_CHANNEL_COUNT] = {OPENKNX_SWA_STATUS_PINS};
#endif
#ifdef OPENKNX_SWA_SWITCH_PINS
const uint16_t RELAY_SWITCH_PINS[OPENKNX_SWA_CHANNEL_COUNT] = {OPENKNX_SWA_SWITCH_PINS};
#endif

class SwitchActuatorModule : public OpenKNX::Module
{
  public:
    SwitchActuatorModule();
    ~SwitchActuatorModule();

    void processInputKo(GroupObject &iKo) override;
    void setup(bool configured) override;
    void loop() override;

    void doSwitchChannel(uint8_t channelIndex, bool active, bool syncSwitch = true);

    bool getChannelStatus(uint8_t channelIndex);

    // visible channel by index, nullptr if not visible (synchronous switching)
    SwitchActuatorChannel *getChannel(uint8_t channelIndex);
    uint8_t visibleChannelCount();

    // overtemperature with "Kanäle abschalten" is active: relays must not be switched on
    bool isOverTemperature();

    // interlock ("Verriegelung"): index of the channel interlocked with this channel, -1 if none or not valid
    int8_t interlockPartner(uint8_t channelIndex);
    // interlock: pause between switching off one channel and switching on the other one (setting of the owner channel)
    uint16_t interlockPauseMS(uint8_t channelIndex);
    // roller shutter: owner of the roller shutter this channel belongs to (owner or interlocked channel), -1 if none
    int8_t shutterOwner(uint8_t channelIndex);
    // current of a relay: the application passes each measured current of a relay (A, e.g. from the measurement
    // callback of OFM-PowerSensor; measurement n belongs to relay n). Used by the travel time measurement of a roller
    // shutter and, with OPENKNX_SWA_OVERLOAD_CURRENT (highest current of the relays in mA), by the overload protection:
    // above the limit the relay is switched off at once (also locked or with stair light, a roller shutter stops), once
    // per rise above the limit. No ETS settings, also without a configuration.
    void processCurrent(uint8_t channelIndex, float ampere);
    // latest current of a relay in A (absolute value), false without a value in the last SWA_CURRENT_MAX_AGE_MS
    bool relayCurrent(uint8_t channelIndex, float &ampere);

    void writeFlash() override;
    void readFlash(const uint8_t* data, const uint16_t size) override;
    uint16_t flashSize() override;
    void processBeforeRestart() override;

    void savePower() override;
    bool restorePower() override;

    const std::string name() override;
    const std::string version() override;

    void showHelp() override;
    bool processCommand(const std::string cmd, bool diagnoseKo) override;
    void runTestMode();

  private:
    void testSwitchRelay(uint8_t channelIndex, bool active);
    void processTemperature();
    void setTemperatureAlarm(bool alarm);

    SwitchActuatorChannel *channel[OPENKNX_SWA_CHANNEL_COUNT];
    bool _keptOutputsSettled = false; // relay hold over a restart: first loop done

    // interlock: partner of each channel (-1 = none) and the channel that owns the pair (stores the pause)
    int8_t _interlockPartner[OPENKNX_SWA_CHANNEL_COUNT];
    int8_t _interlockOwner[OPENKNX_SWA_CHANNEL_COUNT];
    // roller shutter: owner of the roller shutter (-1 = none), for the owner and its interlocked channel
    int8_t _shutterOwner[OPENKNX_SWA_CHANNEL_COUNT];
    // overload: the previous current of the relay was above the limit (a new trip needs a value below)
    bool _overloadAbove[OPENKNX_SWA_CHANNEL_COUNT] = {};
    // latest current of each relay (processCurrent()) and its time, 0 = none yet
    float _relayCurrent[OPENKNX_SWA_CHANNEL_COUNT] = {};
    uint32_t _relayCurrentMS[OPENKNX_SWA_CHANNEL_COUNT] = {};
    void setupInterlock(bool configured);

    // device temperature (optional, see SwaDrivers.h)
    SwaTemperatureSensor *_temperatureSensor = nullptr;
    bool _overTemperature = false;            // alarm active, ends with the hysteresis
    bool _overTemperatureSwitchedOff = false; // relays switched off and blocked, ends below the lock value
    uint32_t _overTemperatureTimer = 0;       // delay until the monitoring triggers
    uint32_t _overTemperatureCyclicTimer = 0; // cyclic resend of the alarm
    bool _temperatureAlarmPending = false;    // alarm set before the startup delay, sent once afterwards
    bool _temperaturePrimed = false;
    float _temperatureLastSent = 0.0f;
    uint32_t _temperatureCyclicTimer = 0;

    // the next writeFlash is the forced save right before a deliberate restart (roller shutter positions valid)
    bool _cleanSave = false;
};

extern SwitchActuatorModule openknxSwitchActuatorModule;