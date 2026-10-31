#pragma once
#ifdef OPENKNX_SWA_I2C_DIAG
    #include "OpenKNX.h"

    #define OPENKNX_SWA_DIAG_CHECK_INTERVAL 2000  // ms, periodic check of the port expander
    #define OPENKNX_SWA_DIAG_RETRY_INTERVAL 60000 // ms, retry of a failed auto recovery
    #define OPENKNX_SWA_DIAG_EVENTS 8             // size of the event log
    #define OPENKNX_SWA_DIAG_12V_INTERVAL 100     // ms
    #define OPENKNX_SWA_DIAG_12V_STARTUP 10000    // ms, buffer capacitors are charging
    #define OPENKNX_SWA_DIAG_12V_LOW 9000         // mV
    #define OPENKNX_SWA_DIAG_12V_OK 10000         // mV

/*
 * Diagnostics and recovery for the I2C port expander driving the relays.
 * Detects a lost/corrupted expander state, logs a snapshot, reports it on the diagnose KO
 * and (if auto recovery is active) recovers with escalating steps: reinit -> I2C bus recovery -> hardware reset.
 */
class SwitchActuatorDiag
{
  public:
    enum Cause : uint8_t
    {
        CauseNone,
        CauseBus,        // registers could not be read
        CauseConfig,     // configuration register differs (e.g. expander was reset)
        CauseOutput,     // output register differs
        CausePin,        // pin level differs from output register
        CauseLowVoltage, // 12V relay supply too low
        CauseCount
    };

    enum Recovery : uint8_t
    {
        RecoveryNone = 0,
        RecoveryReinit = 1,
        RecoveryBus = 2,
        RecoveryHwReset = 3,
        RecoveryFailed = 4,
        RecoveryCount
    };

    void setup();
    void loop();
    void notifyPulse(uint8_t channelIndex);
    void showHelp();
    bool processCommand(const std::string cmd, bool diagnoseKo);
    std::string logPrefix();

  private:
    struct Event
    {
        uint32_t uptime;     // s
        uint32_t sincePulse; // ms since last relay pulse
        uint16_t voltage;    // mV
        uint8_t cause;
        uint8_t recovery;
        uint8_t input;
        uint8_t output;
        uint8_t config;
        uint8_t expectedOutput;
        uint8_t expectedConfig;
        uint8_t wireError;
        uint8_t lines;
        uint8_t pulseChannel;
    };

    uint8_t _expander = 0;
    bool _auto = true;
    bool _faulty = false;
    bool _pinFault = false;
    bool _lowVoltage = false;
    uint32_t _setupTime = 0;
    uint32_t _lastCheck = 0;
    uint32_t _lastRecovery = 0;
    uint32_t _last12V = 0;
    uint32_t _lastPulse = 0;
    uint8_t _lastPulseChannel = 0xFF;
    uint8_t _pulseChecks = 0;
    uint16_t _voltage = 0;
    uint16_t _voltageMin = 0xFFFF;
    uint32_t _wireErrorSum = 0;

    uint32_t _causeCount[CauseCount] = {};
    uint32_t _recoveryCount[RecoveryCount] = {};
    uint32_t _eventCount = 0;
    uint32_t _faultEvent = 0; // number of the event of the current fault
    Event _events[OPENKNX_SWA_DIAG_EVENTS] = {};

    Cause check(OpenKNX::GPIO::DiagInfo &info);
    uint32_t recordEvent(Cause cause, OpenKNX::GPIO::DiagInfo &info);
    Recovery recover();
    void handleFault(Cause cause, OpenKNX::GPIO::DiagInfo &info);
    void measureVoltage();
    void reply(bool diagnoseKo, const char *format, ...);
    void showEvent(bool diagnoseKo, uint8_t index);
};
#endif
