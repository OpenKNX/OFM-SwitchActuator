#pragma once
#include "OpenKNX.h"
#include "StatusOutput.h"
#include "Drivers/SwaDrivers.h"
#include "knxprod.h"

// The power measurement is a module of its own (OFM-PowerSensor, prefix PWR), there is no C++ interface to it: the roller
// shutter reads its motor current from a KO ("Bestehendes KO verwenden", SwitchActuatorShutter.cpp), the load monitoring (load states
// with alarm KOs) stays in PWR and does not switch the channel (connect an alarm KO to the lock KO of the channel).
// Operating hours counters are in OFM-Meter (e.g. with the status KO of the channel as existing KO).

#define SWITCH_DEBOUNCE 250

// roller shutter position or slat position in the flash: unknown
#define SWA_SHUTTER_FLASH_UNKNOWN 255

class SwitchActuatorChannel : public OpenKNX::Channel
{
  private:
    const std::string name() override;
    bool statusDuringLock;
    uint32_t statusCyclicSendTimer = 0;
    uint32_t turnOnDelayTimer = 0;
    uint32_t turnOffDelayTimer = 0;
    uint32_t switchLastTrigger = 0;
    // a status set before the startup delay has elapsed is sent once afterwards (the network is not connected before)
    bool _statusPending = false;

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
    bool _outputWritten = false;     // the output was set since the start (relay hold over a restart)
    bool _offSinceValid = false;     // false: off since the start
    uint32_t _offSince = 0;          // relay output switched off at (millis)
    SwitchActuatorChannel *interlockPartner();
    // relay output with the operation mode, remembers when it was switched off
    void writeOutput(bool on, bool operationMode);
    bool isLocked();

    // roller shutter ("Rollladen", see SwitchActuatorShutter.cpp): the owner of an interlocked pair drives both relays
    enum ShutterDir : uint8_t
    {
        SH_STOP,
        SH_UP,
        SH_DOWN,
    };
    bool _shutter = false;            // this channel is the owner of a roller shutter
    float _shPos = 0.0f;              // 0 top (open) .. 1 bottom (closed)
    bool _shPosKnown = false;
    ShutterDir _shDir = SH_STOP;
    float _shTarget = -1.0f;          // target position, 0 or 1: end position with the overrun
    float _shAfterReference = -1.0f;  // position to drive to after the reference run (position was unknown)
    uint32_t _shOverrunMS = 0;        // time already run in the end position
    uint32_t _shLastLoop = 0;
    bool _shMovingSent = false;
    int8_t _shTopSent = -1;
    int8_t _shBottomSent = -1;
    // blind ("Jalousie"): the slats turn first at the start of each movement (down: close, up: open)
    bool _blind = false;
    float _slPos = 0.0f;              // 0 open .. 1 closed
    float _slTarget = -1.0f;          // slat target of a slat movement
    float _slRestore = -1.0f;         // slat position to restore after a position drive
    float _slAfterReference = -1.0f;  // slat position to drive to after the reference run
    int32_t _shStepMS = 0;            // remaining time of a slat step
    // end position detection by the current ("Automatische Fahrzeitmessung")
    bool _shAuto = false;             // travel times measured by the current (existing KO or own current KOs)
    // motor current: existing KOs of the device ("Bestehendes KO verwenden", up and down) or the own KOs
    // "Motorstrom Auf/Ab" (external measurement); index 0 up, 1 down
    bool _shCurExternal = false;
    uint16_t _shCurKo[2] = {0, 0};    // existing KO: KO numbers (0 = none)
    uint16_t _shCurDelayMS = 0;       // external: delay of the measurement ("Verzögerung der Strommessung")
    float _shExtCurrent[2] = {0.0f, 0.0f}; // external: last received current in A
    bool _shExtValid[2] = {false, false};  // external: a current has been received
    uint16_t shutterCurrentKo(uint16_t number);
    bool shutterReadCurrent(bool up, float &current);
    bool _shSwitchOffCurrent = false; // "Relais ausschalten: über Motorstrom"
    bool _shEndSeen = false;          // end position of this movement already detected
    uint8_t _tmPhase = 0;             // travel time measurement: 0 off, 1 to the top, 2 down (measures), 3 up (measures)
    bool _tcValid = false;            // running correction: movement from one end position to the other
    uint32_t _tmTime[2] = {0, 0};     // measured travel time up, down in ms (0 = not measured)
    void startTravelMeasure();
    void shutterEndReached(bool up);
    bool _shEndDetect = false;
    uint32_t _shRunMS = 0;            // time the relay of the movement is on
    uint32_t _shLowMS = 0;            // time the current is below the threshold
    bool shutterEndDetected(SwitchActuatorChannel *relay, bool up, uint32_t dt);
    // motor model: start and stop delay ("Einschalt-/Ausschaltverzögerung Motor")
    bool _mtOn = false;               // a relay of the motor is on
    bool _mtUp = false;               // direction of the last movement
    uint32_t _mtOnMS = 0;             // time the relay is on
    uint32_t _mtCoastMS = 0;          // remaining run on after switching off
    bool _shStatusPending = false;    // status after the run on
    bool _shStartupStatus = true;     // send the known position once after the startup delay
    uint32_t shutterTravelMS(bool up);
    int32_t shutterStartDelayMS();
    int32_t shutterStopDelayMS();
    void shutterAdvance(float &pos, float &slat, bool up, float ms);
    void shutterStoppedStatus();
    void shutterTimedStep(bool down, int32_t relayMS);
    void processShutterScene(uint8_t sceneNumber);
    // owner or interlocked channel of a roller shutter
    bool isShutterRelay();
    // relay that drives up or down ("Fahrtrichtung")
    SwitchActuatorChannel *shutterRelay(bool up);
    bool isShutterMoving();
    void setupShutter();
    void loopShutter();
    // KOs of the owner, false if not a roller shutter KO
    bool processShutterInput(GroupObject &ko);
    void processShutterLock(bool lock);
    void shutterAction(uint8_t action);
    void shutterStart(ShutterDir dir);
    void shutterClearTargets();
    void shutterMove(ShutterDir dir, float target);
    void shutterGoto(float target);
    void shutterReference();
    void slatGoto(float target);
    void slatStep(bool close);
    void shutterStop();
    void shutterFinished();
    void sendShutterStatus(bool send);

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
    // start after a voltage loss (detection by SAVE_INTERRUPT_PIN, saved by savePower()): "bei Busspannungswiederkehr",
    // with "keine Änderung" the saved state
    void restoreStateAfterPowerLoss(bool saved);
    // relay hold over a deliberate restart (see SwaRelayDriver::holdForRestart()): latch the output right before the
    // restart (not for a roller shutter relay), and after the restore from the flash bring an output that was kept but
    // not set again into the safe state (coil off)
    void holdForRestart();
    void settleKeptOutput();

    // switch relay directly without KNX logic (test mode), switches the interlocked channel off before
    void testRelay(bool active);

    // interlock: the other channel switches on, cancel a pending switch on and a switch on delay, switch off
    void interlockRelease();
    // interlock: relay output off for at least the given time
    bool isOffLongerThan(uint32_t ms);

    // roller shutter: button of a relay (up or down), position for the flash (255 unknown), restore after restart
    void shutterButton(bool up);
    uint8_t shutterPositionByte() const;
    uint8_t shutterSlatByte() const;
    // measured travel times for the flash (0 = not measured)
    uint32_t shutterMeasuredMS(bool up) const;
    void restoreShutterTimes(uint32_t upMS, uint32_t downMS);
    void restoreShutterPosition(uint8_t value, uint8_t slat);
    // roller shutter: at rest (relays off, motor run on finished), the position for the flash is final
    bool isShutterAtRest();
};
