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

    // stair light ("Zusatzfunktionen" -> "Treppenlicht aktivieren")
    enum StairPhase : uint8_t
    {
        STAIR_IDLE,    // stair light not running
        STAIR_ON,      // stair light time running
        STAIR_WARN,    // prewarning: output off for the warning duration
        STAIR_PREWARN, // prewarning: output on again for the prewarning time
    };
    StairPhase stairPhase = STAIR_IDLE;
    uint32_t stairTimer = 0;

    // switched off by protectionOff(true), switch on again with reactivate(); any switching in the meantime clears it
    bool _reactivatePending = false;

    // interlock ("Verriegelung"): never both channels of a pair on. Switching on switches the other channel off first and
    // waits for the pause ("Umschaltpause") since it was switched off, the last command wins
    bool _interlockPending = false;  // switch on as soon as the pause has passed
    bool _outputOn = false;          // output on (before the inversion for the operation mode "Öffner")
    bool _offSinceValid = false;     // false: off since the start
    uint32_t _offSince = 0;          // relay output switched off at (millis)
    SwitchActuatorChannel *interlockPartner();
    // relay output with the operation mode, remembers when it was switched off
    void writeOutput(bool on, bool operationMode);
    bool isLocked();

    // synchronous switching: set the outputs of all channels following this main channel
    void setOutputGroup(bool on);
    void switchFollowers(bool active);

    void startStairLight();
    void stopStairLight();

    bool isStairLight();
    void processStairLight(bool on);
    void loopStairLight();
    void sendStatus(bool active);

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

    // channel activity ("Kanalaktivität") 0 inactive, 1 active, 2 without function; an active channel with a sync target n switches synchronously to channel n
    bool isChannelActive();
    bool isFollower();
    // index of the main channel of a synchronous channel, -1 if none or invalid
    // (main channel must be active and must not be this channel)
    int8_t mainChannelIndex();
    // a synchronous channel follows its main channel: output and status only, no own logic
    void followMain(bool active, bool operationMode);
    // set only the relay output (stair light prewarning), status unchanged
    void setOutput(bool on, bool operationMode);

    // protective switch off (overtemperature, load switch off of OFM-PowerSensor): ignores lock, delays and stair light;
    // reactivate: remember a channel that was on, reactivate() switches it on again (overtemperature "Kanäle reaktivieren")
    void protectionOff(bool reactivate = false);
    // switch on again after a protective switch off, unless the channel was switched in the meantime
    void reactivate();
    void savePower();
    bool restorePower();

    // restore relay state after restart (from flash), starts the stair light time if needed
    void restoreState(bool active);

    // switch relay directly without KNX logic (test mode), switches the interlocked channel off before
    void testRelay(bool active);

    // interlock: the other channel switches on, cancel a pending switch on and a switch on delay, switch off
    void interlockRelease();
    // interlock: relay output off for at least the given time
    bool isOffLongerThan(uint32_t ms);
};
