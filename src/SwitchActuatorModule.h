#pragma once
#include "OpenKNX.h"
#include "SwitchActuatorChannel.h"
#include "hardware.h"
#include "knxprod.h"

#define OPENKNX_SWA_FLASH_VERSION 0
#define OPENKNX_SWA_FLASH_MAGIC_WORD 3441922009
#define OPENKNX_LEDFUNC_SWA_STATUS 800
#define OPENKNX_LEDFUNC_SWA_CHANNEL_STATUS (OPENKNX_LEDFUNC_SWA_STATUS + _channelIndex + 1)

// Relay and temperature sensor hardware is handled by drivers, see SwaDrivers.h. The power measurement is a module of
// its own (OFM-PowerSensor), there is no C++ interface to it. Operating hours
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

    void writeFlash() override;
    void readFlash(const uint8_t* data, const uint16_t size) override;
    uint16_t flashSize() override;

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

    // interlock: partner of each channel (-1 = none) and the channel that owns the pair (stores the pause)
    int8_t _interlockPartner[OPENKNX_SWA_CHANNEL_COUNT];
    int8_t _interlockOwner[OPENKNX_SWA_CHANNEL_COUNT];
    void setupInterlock(bool configured);

    // device temperature (optional, see SwaDrivers.h)
    SwaTemperatureSensor *_temperatureSensor = nullptr;
    bool _overTemperature = false;            // alarm active, ends with the hysteresis
    bool _overTemperatureSwitchedOff = false; // relays switched off and blocked, ends below the lock value
    uint32_t _overTemperatureTimer = 0;       // delay until the monitoring triggers
    uint32_t _overTemperatureCyclicTimer = 0; // cyclic resend of the alarm
    bool _temperaturePrimed = false;
    float _temperatureLastSent = 0.0f;
    uint32_t _temperatureCyclicTimer = 0;
};

extern SwitchActuatorModule openknxSwitchActuatorModule;