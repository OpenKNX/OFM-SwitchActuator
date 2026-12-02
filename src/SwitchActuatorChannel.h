#pragma once
#include "OpenKNX.h"
#include "StatusOutput.h"
#include "Drivers/SwaDrivers.h"
#include "knxprod.h"

// The power measurement is a module of its own (OFM-PowerSensor, prefix PWR), there is no C++ interface to it: the load
// monitoring (load states with alarm KOs) stays in PWR and does not switch the channel (connect an alarm KO to the lock KO
// of the channel).
// Operating hours counters are in OFM-Meter (e.g. with the status KO of the channel as existing KO).

#define SWITCH_DEBOUNCE 250

class SwitchActuatorChannel : public OpenKNX::Channel
{
  private:
    const std::string name() override;
    bool statusDuringLock;
    uint32_t statusCyclicSendTimer = 0;
    uint32_t turnOnDelayTimer = 0;
    uint32_t turnOffDelayTimer = 0;
    uint32_t switchLastTrigger = 0;

    // hardware driver, see SwaDrivers.h
    SwaRelayDriver *_relay;

    // relay output with the operation mode
    void writeOutput(bool on, bool operationMode);

    void doSwitchInternal(bool active, bool syncSwitch = true);
    void processSwitchInput(bool newActive);
    void processLockInput(bool newActive);
    void processScene(uint8_t sceneNumber, bool learn);

  protected:

  public:
    SwitchActuatorChannel(uint8_t iChannelNumber, SwaRelayDriver *relay);
    ~SwitchActuatorChannel();

    void processInputKo(GroupObject &iKo) override;
    void setup(bool configured) override;
    void loop() override;

    void doSwitch(bool active, bool syncSwitch = true);
    bool isRelayActive();
    void savePower();
    bool restorePower();

    // switch relay directly without KNX logic (test mode)
    void testRelay(bool active);
};
